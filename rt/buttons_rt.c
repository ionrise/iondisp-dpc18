/* buttons_rt.c - keys of the second DPC18 board, as Bafang's own firmware reads them.
 *
 * GPIO3_14..16 are inputs with pull-ups, high at rest; GPIO3_17 is an output. Some keys short a line to
 * ground, others short it to GPIO3_17. Bafang reads the lines once with GPIO3_17 low and once with it high:
 * a line low both times is a ground key, a line low only while GPIO3_17 is low is a key on GPIO3_17.
 *
 *   line   ground key   key on GPIO3_17
 *   14     POWER        -
 *   15     DOWN (-)     LIGHT
 *   16     UP (+)       INFO (i)
 * (checked on the display) */
#include "buttons.h"
#include "board.h"
#include "rt1062.h"
#include "system.h"

#define LONG_TICKS 120  /* 1.2 s at 10 ms */

static uint8_t stable[BTN_COUNT], cnt[BTN_COUNT], ev[BTN_COUNT], long_sent[BTN_COUNT];
static uint16_t held_ticks[BTN_COUNT];

/* one phase per scan, as Bafang: the keys on GPIO3_17 are slow (a resistor and capacitor), so a line needs
 * milliseconds to follow GPIO3_17; read 20 us after the flip, LIGHT looked like DOWN and INFO like UP */
static uint8_t phase;
static uint32_t lo, hi;
static void read_keys(uint8_t now[BTN_COUNT]) {
    if (!phase) { lo = ~GPIO3->PSR; GPIO3->DR_SET = 1u << 17; }   /* 1 = line low, GPIO3_17 low for 10 ms */
    else        { hi = ~GPIO3->PSR; GPIO3->DR_CLR = 1u << 17; }   /* GPIO3_17 high for 10 ms: ground keys only */
    phase ^= 1u;
    /* POWER counts only after its line has been high once since start-up: on BESST's supply the line stays low
     * (it read as a long press, and the display switched itself off), and on battery it is still held from
     * switching on */
    static uint8_t power_armed;
    if (!((hi >> 14) & 1u) && phase == 0) power_armed = 1;   /* a full lo/hi pair has been read */
    now[BTN_POWER] = power_armed ? (hi >> 14) & 1u : 0;
    now[BTN_DOWN]  = (hi >> 15) & 1u;
    now[BTN_UP]    = (hi >> 16) & 1u;
    now[BTN_LIGHT] = ((lo & ~hi) >> 15) & 1u;
    now[BTN_INFO]  = ((lo & ~hi) >> 16) & 1u;
}

void buttons_scan(void) {
    uint8_t now[BTN_COUNT];
    read_keys(now);
    for (int b = 0; b < BTN_COUNT; b++) {
        int r = now[b];
        if (r != stable[b]) {
            if (++cnt[b] >= 6) {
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
