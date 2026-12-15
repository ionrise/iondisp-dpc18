/*
 * ionlink_port.c - ionlink platform layer for the DPC18: the IONRISE byte stream over CAN.
 *
 * Transport (docs/IONRISE_CAN.md): the UART framing of IONRISE (0xA5 sync, length, CRC) is kept unchanged and its
 * bytes travel in CAN frames of 1..8 bytes, in order, 250 kbit/s, 29-bit IDs in the Bafang layout with op 7
 * (unused by Bafang) and cmd 0x4952 ("IR"):
 *   display -> controller  0x03174952  (src 3, dst 2)
 *   controller -> display  0x021F4952  (src 2, dst 3)
 */
#include "ionlink_port.h"
#include "ionlink.h"
#include "settings.h"
#include "system.h"
#include "can.h"
#include <string.h>

#define PROFILE_ADDR store_addr(STORE_PROFILE)     /* see settings.h */
#define ION_CMD   0x4952u
#define ION_OP    7u

static uint8_t attached;

uint32_t il_millis(void) { return millis(); }

void il_uart_send(const uint8_t *p, uint8_t n) {
    while (n) {
        uint8_t k = n > 8 ? 8 : n;
        for (uint32_t t0 = millis(); !can_send(CANID(N_DISP, N_CTRL, ION_OP, ION_CMD), p, k);)
            if (millis() - t0 > 3u) return;           /* nobody acknowledges (no controller): drop, ionlink retries */
        p += k; n = (uint8_t)(n - k);
    }
}

void il_uart_attach(uint8_t on) { attached = on; }
uint32_t il_random(void) { return millis() ^ (SYST_CVR << 12) ^ (ADC1_DR << 20) ^ 0x5A5A1234u; }
void il_profile_read(void *dst, unsigned len) { memcpy(dst, (const void *)PROFILE_ADDR, len); }
void il_profile_write(const void *src, unsigned len) { settings_store_page(PROFILE_ADDR, src, len); }

/* called by main.c for every received frame; 1 = it was IONRISE */
int il_can_frame(const can_frame_t *f) {
    if (!f->ext || f->id != CANID(N_CTRL, N_DISP, ION_OP, ION_CMD)) return 0;
    if (attached) for (uint8_t i = 0; i < f->len; i++) ionlink_rx_byte(f->data[i]);
    return 1;
}
