/*
 * candisp.c - registers the display answers on the Bafang CAN bus (docs/BAFANG_CAN.md):
 *   6000 hardware, 6001 software, 6002 model, 6003 serial, 6004 customer number: long responses
 *   (op 4 start with the length, op 5/6 data frames; the reader acknowledges each frame with op 2).
 *   B000 "IONBOOT!": reboot into the CAN bootloader (src/bootshare.h).
 * The strings say iondisp, not the stock ones, so BESST never mistakes this firmware for Bafang's.
 */
#include "candisp.h"
#include "bootshare.h"
#include "system.h"
#include <string.h>

#ifndef FW_VER
#define FW_VER "dev"
#endif

volatile uint8_t g_boot_req;
static char serial[21];
static char sw[24];

static const char *info_str(uint32_t cmd) {
    switch (cmd) {
    case 0x6000: return "iondisp DPC18";
    case 0x6001: return sw;
    case 0x6002: return "iondisp DPC18.CAN";
    case 0x6003: return serial;
    case 0x6004: return " ";
    }
    return 0;
}

static struct { const char *s; uint32_t len, pos, idx, dst, t; int active; } lr;

static void long_next(void) {
    uint32_t n = lr.len - lr.pos;
    if (n > 8) n = 8;
    int last = lr.pos + n >= lr.len;
    if (!can_send(CANID(N_DISP, lr.dst, last ? OP_LEND : OP_LCONT, lr.idx), lr.s + lr.pos, (uint8_t)n)) return;
    lr.pos += n; lr.idx++; lr.t = millis();
    if (last) lr.active = 0;
}

int candisp_frame(const can_frame_t *f) {
    if (!f->ext || CANID_DST(f->id) != N_DISP) return 0;
    uint32_t src = CANID_SRC(f->id), op = CANID_OP(f->id), cmd = CANID_CMD(f->id);
    if (!serial[0]) { chip_serial(serial); strcpy(sw, "iondisp "); strncat(sw, FW_VER, sizeof sw - 9); }

    if (op == OP_WRITE && cmd == BL_ENTER && f->len == 8 && !memcmp(f->data, BL_ENTER_KEY, 8)) {
        uint8_t st = ST_OK;
        can_send(CANID(N_DISP, src, OP_RESP, cmd), &st, 1);
        g_boot_req = 1;
        return 1;
    }
#ifdef PLAT_RT
    /* BESST's update request, as Bafang's own app on this board takes it: read 0x4000 with the file's
     * header bytes 03 50 03 (00). Hand over to Bafang's updater, which then takes the file. */
    if (op == OP_READ && cmd == 0x4000 && f->len >= 3 && f->data[0] == 0x03 && f->data[1] == 0x50 &&
        f->data[2] == 0x03 && (f->len < 4 || f->data[3] == 0)) {
        g_boot_req = 1;
        return 1;
    }
#endif
    if (op == OP_READ) {
        const char *s = info_str(cmd);
        if (!s) return 0;
        lr.s = s; lr.len = (uint32_t)strlen(s); lr.pos = 0; lr.idx = 0; lr.dst = src; lr.t = millis(); lr.active = 1;
        uint8_t b = (uint8_t)lr.len;
        can_send(CANID(N_DISP, src, OP_LSTART, cmd), &b, 1);
        return 1;
    }
    if (op == OP_RESP && lr.active && src == lr.dst) { long_next(); return 1; }   /* acknowledge: next frame */
    return 0;
}

void candisp_poll(uint32_t now) {
    if (lr.active && now - lr.t > 100u) long_next();
}
