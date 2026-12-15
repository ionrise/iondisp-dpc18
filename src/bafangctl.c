/*
 * bafangctl.c - Bafang CAN controller protocol, display side. See bafangctl.h.
 *
 * Controller -> all (src 2, dst 0x1F, op 0), little-endian:
 *   0x3200  b0 battery %, b1-2 distance counter 10 m, b3 cadence rpm, b4-5 torque (raw), b6-7 range 0.01 km
 *   0x3201  b0-1 speed 0.01 km/h, b2-3 current 0.01 A (signed), b4-5 voltage 0.01 V, b6 controller temp +40,
 *           b7 motor temp +40 (0 or 0xFF: no sensor)
 *   op 7, sub 0, from nodes 1/2/4: error, b0 = code (shown in decimal, as on Bafang displays: 30 -> E30)
 * Display -> controller (src 3, dst 2, op 0):
 *   0x6300  every 100 ms: levels (3/5/9), assist code, light (bit 0), 1
 *   0x6303  every 1 s: auto-off minutes (0xFF = never)
 */
#include "bafangctl.h"
#include <string.h>

static ion_telem_t t;
static uint32_t t_rx, t_tx, t_tx1;
static uint8_t seen, have, soc = 255, err;
static uint32_t err_ms;

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static uint8_t to_bcd(uint8_t v) { return v < 100 ? (uint8_t)(((v / 10) << 4) | (v % 10)) : 0x99; }

int bafang_frame(const can_frame_t *f) {
    if (!f->ext) return 0;
    uint32_t src = CANID_SRC(f->id), dst = CANID_DST(f->id), op = CANID_OP(f->id), cmd = CANID_CMD(f->id);
    extern uint32_t il_millis(void);
    if (op == 7 && (src == N_SENSOR || src == N_CTRL || src == N_BATT) && (cmd & 0xFF) == 0 && f->len >= 1) {
        err = f->data[0]; err_ms = il_millis();
        return 1;
    }
    if (src != N_CTRL || dst != 0x1F || op != OP_WRITE) return 0;
    const uint8_t *b = f->data;
    if (cmd == 0x3201 && f->len >= 8) {
        if (!have) { memset(&t, 0, sizeof t); t.throttle = 255; t.duty = 255; t.torque = 0xFFFF; t.cadence = 255; }
        have = 1; seen = 1; t_rx = il_millis();
        t.speed_x100 = u16(b);
        int32_t cur = (int16_t)u16(b + 2);                       /* 0.01 A */
        t.batt_dA = (int16_t)(cur / 10);
        t.volt_x100 = u16(b + 4);
        t.phase_dA = INT16_MIN;
        t.ctrl_temp = (int8_t)(b[6] ? b[6] - 40 : -128);
        t.motor_temp = (int8_t)(b[7] && b[7] != 0xFF ? b[7] - 40 : -128);
        return 1;
    }
    if (cmd == 0x3200 && f->len >= 8) {
        seen = 1;
        soc = b[0] <= 100 ? b[0] : 255;
        t.cadence = b[3];
        return 1;
    }
    return cmd >= 0x3200 && cmd <= 0x32FF;                      /* other controller broadcasts: not used yet */
}

static uint8_t assist_code(uint8_t assist, uint8_t levels) {
    static const uint8_t c3[] = {0x00, 0x0C, 0x02, 0x03};
    static const uint8_t c5[] = {0x00, 0x0B, 0x0D, 0x15, 0x17, 0x03};
    static const uint8_t c9[] = {0x00, 0x01, 0x0B, 0x0C, 0x0D, 0x02, 0x15, 0x16, 0x17, 0x03};
    if (levels <= 3) return c3[assist > 3 ? 3 : assist];
    if (levels <= 5) return c5[assist > 5 ? 5 : assist];
    return c9[assist > 9 ? 9 : assist];
}

void bafang_poll(uint32_t now, uint8_t assist, uint8_t levels, uint8_t light, uint8_t walk, uint8_t auto_off_min) {
    uint8_t nl = levels <= 3 ? 3 : levels <= 5 ? 5 : 9;
    if (now - t_tx >= 100u) {
        uint8_t p[4] = { nl, walk ? 0x06 : assist_code(assist, levels), (uint8_t)(light ? 1 : 0), 1 };
        if (can_send(CANID(N_DISP, N_CTRL, OP_WRITE, 0x6300), p, 4)) t_tx = now;
    }
    if (now - t_tx1 >= 1000u) {
        uint8_t m = auto_off_min ? auto_off_min : 0xFF;
        if (can_send(CANID(N_DISP, N_CTRL, OP_WRITE, 0x6303), &m, 1)) t_tx1 = now;
    }
    /* an error report stands until the controller stops repeating it */
    t.error_code = (err && now - err_ms < 3000u) ? to_bcd(err) : 0;
}

int bafang_seen(void) { return seen; }
int bafang_comm_ok(void) { extern uint32_t il_millis(void); return have && il_millis() - t_rx < 1500u; }
const ion_telem_t *bafang_telem(void) { return &t; }
uint8_t bafang_soc(void) { return soc; }
