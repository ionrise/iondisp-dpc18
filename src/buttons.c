/* buttons.c - three keys of the DPC18 pad, debounced (10 ms scan), click / long press events.
 * iondisp roles: POWER = L2 (middle: click = next screen, hold = off), UP = L1, DOWN = L3. */
#include "buttons.h"
#include "board.h"

#define LONG_TICKS 120  /* 1.2 s at 10 ms */

static uint8_t stable[BTN_COUNT], cnt[BTN_COUNT], ev[BTN_COUNT], long_sent[BTN_COUNT];
static uint16_t held_ticks[BTN_COUNT];

static int raw(int b) {
    if (b == BTN_POWER) return !pin_read(PIN_BTN_L2);
    if (b == BTN_UP)    return !pin_read(PIN_BTN_L1);
    return !pin_read(PIN_BTN_L3);
}

void buttons_scan(void) {
    for (int b = 0; b < BTN_COUNT; b++) {
        int r = raw(b);
        if (r != stable[b]) {
            if (++cnt[b] >= 6) {                  /* 60 ms: L1 bounces ~50 ms */
                stable[b] = (uint8_t)r; cnt[b] = 0;
                if (!r && !long_sent[b]) ev[b] = EV_CLICK;
                held_ticks[b] = 0; long_sent[b] = 0;
            }
        } else cnt[b] = 0;
        if (stable[b] && !long_sent[b] && ++held_ticks[b] >= LONG_TICKS) {
            ev[b] = EV_LONG; long_sent[b] = 1;
        }
    }
}

uint8_t buttons_event(int b) { uint8_t e = ev[b]; ev[b] = EV_NONE; return e; }
int buttons_held(int b) { return stable[b]; }
