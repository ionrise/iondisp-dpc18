/* DPC18 test firmware 0.1: proves the flash, CAN and BESST path on the blank board.
 * - Backlight (PA7) on. Any button press (PC0..PC4, active low assumed) blinks it off for 150 ms.
 * - bxCAN1 on PA11/PA12, 250 kbit/s, 29-bit IDs, acts as Bafang display node 3:
 *     broadcasts 03106300 [05 0B 01 01] every 110 ms and 03106303 [05] every 1 s (as the stock display does),
 *     answers BESST (node 5) reads of 6000..6004 with long responses carrying iondisp strings,
 *     acknowledges writes (e.g. 6202 clock) by echoing them with op 2.
 * - Debug state in RAM (struct dbg, address from the map file) for reading over SWD.
  * Screen: status page (title, serial, live L1/L2/L3, press count, CAN counters) via src/lcd.c.
 * Clock: HSI 16 MHz, no PLL. */
#include <stdint.h>
#include "../../src/board.h"
#include "../../src/lcd.h"

#define REG(a) (*(volatile uint32_t *)(a))
#define GPIOA_ 0x40020000u
#define GPIOC_ 0x40020800u
#define MODER(p) REG((p) + 0x00)
#define PUPDR(p) REG((p) + 0x0C)
#define IDR(p)   REG((p) + 0x10)
#define BSRR(p)  REG((p) + 0x18)
#define AFRH(p)  REG((p) + 0x24)
#define CAN1 0x40006400u
#define CAN_MCR  REG(CAN1 + 0x000)
#define CAN_MSR  REG(CAN1 + 0x004)
#define CAN_TSR  REG(CAN1 + 0x008)
#define CAN_RF0R REG(CAN1 + 0x00C)
#define CAN_ESR  REG(CAN1 + 0x018)
#define CAN_BTR  REG(CAN1 + 0x01C)
#define CAN_TIR(m)  REG(CAN1 + 0x180 + 16 * (m))
#define CAN_TDTR(m) REG(CAN1 + 0x184 + 16 * (m))
#define CAN_TDLR(m) REG(CAN1 + 0x188 + 16 * (m))
#define CAN_TDHR(m) REG(CAN1 + 0x18C + 16 * (m))
#define CAN_RI0R  REG(CAN1 + 0x1B0)
#define CAN_RDT0R REG(CAN1 + 0x1B4)
#define CAN_RDL0R REG(CAN1 + 0x1B8)
#define CAN_RDH0R REG(CAN1 + 0x1BC)
#define CAN_FMR  REG(CAN1 + 0x200)
#define CAN_FM1R REG(CAN1 + 0x204)
#define CAN_FS1R REG(CAN1 + 0x20C)
#define CAN_FFA1R REG(CAN1 + 0x214)
#define CAN_FA1R REG(CAN1 + 0x21C)
#define CAN_F0R1 REG(CAN1 + 0x240)
#define CAN_F0R2 REG(CAN1 + 0x244)
#define SYST_CSR REG(0xE000E010)
#define SYST_RVR REG(0xE000E014)
#define SYST_CVR REG(0xE000E018)
#define UID0 REG(0x1FFF7A10)
#define UID1 REG(0x1FFF7A14)
#define UID2 REG(0x1FFF7A18)

enum { N_SENSOR = 1, N_CTRL = 2, N_DISP = 3, N_BATT = 4, N_BESST = 5 };
enum { OP_WRITE = 0, OP_READ = 1, OP_RESP = 2, OP_LSTART = 4, OP_LCONT = 5, OP_LEND = 6 };
#define CANID(src, dst, op, cmd) (((uint32_t)(src) << 24) | ((uint32_t)(dst) << 19) | ((uint32_t)(op) << 16) | (cmd))

struct dbg_s {
    uint32_t magic, ms, buttons, presses, rx, tx, tx_drop, esr, last_rx_id, last_rx_dl, long_sent;
};
volatile struct dbg_s dbg;

static volatile uint32_t ms;
void SysTick_Handler(void) { ms++; }
void delay_ms(uint32_t n) { uint32_t t = ms; while (ms - t < n) ; }
void delay_us(uint32_t n) { for (volatile uint32_t k = 0; k < n * 4; k++) ; }

static int can_send(uint32_t id, const uint8_t *d, uint32_t n)
{
    uint32_t tsr = CAN_TSR, m;
    if (tsr & (1u << 26)) m = 0; else if (tsr & (1u << 27)) m = 1; else if (tsr & (1u << 28)) m = 2;
    else { dbg.tx_drop++; return 0; }
    uint32_t lo = 0, hi = 0;
    for (uint32_t i = 0; i < n && i < 8; i++) {
        if (i < 4) lo |= (uint32_t)d[i] << (8 * i); else hi |= (uint32_t)d[i] << (8 * (i - 4));
    }
    CAN_TDTR(m) = n; CAN_TDLR(m) = lo; CAN_TDHR(m) = hi;
    CAN_TIR(m) = (id << 3) | (1u << 2) /* IDE */ | 1u /* TXRQ */;
    dbg.tx++;
    return 1;
}

/* ---- long responses (strings), one frame per acknowledge from the reader ---- */
static char serial[24];
static const char *info_str(uint32_t cmd)
{
    switch (cmd) {
    case 0x6000: return "iondisp DPC18 HW";       /* hardware version */
    case 0x6001: return "iondisp 0.1 test";       /* software version */
    case 0x6002: return "iondisp DPC18";          /* model */
    case 0x6003: return serial;                   /* serial: from the chip UID */
    case 0x6004: return " ";                      /* customer number */
    }
    return 0;
}
static struct { const char *s; uint32_t len, pos, idx, cmd, dst, t; int active; } lr;

static void long_next(void)
{
    uint32_t n = lr.len - lr.pos; if (n > 8) n = 8;
    int last = (lr.pos + n >= lr.len);
    can_send(CANID(N_DISP, lr.dst, last ? OP_LEND : OP_LCONT, lr.idx), (const uint8_t *)lr.s + lr.pos, n);
    lr.pos += n; lr.idx++; lr.t = ms;
    if (last) lr.active = 0;
}

static void long_start(uint32_t dst, uint32_t cmd, const char *s)
{
    uint32_t len = 0; while (s[len]) len++;
    lr.s = s; lr.len = len; lr.pos = 0; lr.idx = 0; lr.cmd = cmd; lr.dst = dst; lr.t = ms; lr.active = 1;
    uint8_t b = (uint8_t)len;
    can_send(CANID(N_DISP, dst, OP_LSTART, cmd), &b, 1);
    dbg.long_sent++;
}

static void on_frame(uint32_t id, const uint8_t *d, uint32_t n)
{
    uint32_t src = id >> 24, dst = (id >> 19) & 0x1F, op = (id >> 16) & 7, cmd = id & 0xFFFF;
    if (dst != N_DISP) return;
    if (op == OP_READ) {
        const char *s = info_str(cmd);
        if (s) long_start(src, cmd, s);
    } else if (op == OP_RESP && lr.active && cmd == lr.cmd) {
        long_next();                                   /* reader acknowledged the previous frame */
    } else if (op == OP_WRITE) {
        can_send(CANID(N_DISP, src, OP_RESP, cmd), d, n);   /* acknowledge by echo */
    }
}

static void hex8(char *p, uint32_t v) { for (int i = 7; i >= 0; i--, v >>= 4) p[i] = "0123456789ABCDEF"[v & 15]; }

int main(void)
{
    RCC_AHB1ENR |= (1u << 0) | (1u << 2);              /* GPIOA, GPIOC */
    RCC_APB1ENR |= 1u << 25;                           /* CAN1 */
    MODER(GPIOA_) = (MODER(GPIOA_) & ~(3u << 14)) | (1u << 14);   /* PA7 out: backlight */
    BSRR(GPIOA_) = 1u << 7;
    MODER(GPIOC_) &= ~0x3FFu;                           /* PC0..PC4 inputs (external pull-ups) */
    MODER(GPIOA_) = (MODER(GPIOA_) & ~((3u << 22) | (3u << 24))) | (2u << 22) | (2u << 24);
    AFRH(GPIOA_) = (AFRH(GPIOA_) & ~((0xFu << 12) | (0xFu << 16))) | (9u << 12) | (9u << 16);
    PUPDR(GPIOA_) = (PUPDR(GPIOA_) & ~(3u << 22)) | (1u << 22);

    hex8(serial, UID0); hex8(serial + 8, UID1); /* 16 hex digits + 4 more = 20 chars */
    { char t[8]; hex8(t, UID2); for (int i = 0; i < 4; i++) serial[16 + i] = t[4 + i]; serial[20] = 0; }

    SYST_RVR = 16000 - 1; SYST_CVR = 0; SYST_CSR = 7;  /* 1 ms tick */

    CAN_MCR = 1u;                                      /* INRQ */
    for (uint32_t t = 0; !(CAN_MSR & 1u) && t < 1000000; t++) ;
    CAN_BTR = (0u << 24) | (1u << 20) | (12u << 16) | (4u - 1u);   /* 250 kbit/s, 16 tq, 87.5 % */
    CAN_FMR |= 1u; CAN_FA1R &= ~1u; CAN_FS1R |= 1u; CAN_FM1R &= ~1u; CAN_FFA1R &= ~1u;
    CAN_F0R1 = 0; CAN_F0R2 = 0; CAN_FA1R |= 1u; CAN_FMR &= ~1u;
    CAN_MCR = 1u << 6;                                 /* ABOM: recover from bus-off; leave init */
    for (uint32_t t = 0; (CAN_MSR & 1u) && t < 4000000; t++) ;

    lcd_init();
    lcd_text(16, 24, "IONDISP DPC18", 4, C_WHITE, C_BLACK);
    lcd_text(16, 72, "TEST FIRMWARE 0.1", 2, C_CYAN, C_BLACK);
    lcd_fill_rect(16, 100, 288, 4, C_ORANGE);
    lcd_text(16, 120, "SERIAL", 2, C_GREY, C_BLACK);
    lcd_text(16, 144, serial, 2, C_WHITE, C_BLACK);
    lcd_fill_rect(16, 440, 96, 24, C_RED); lcd_fill_rect(112, 440, 96, 24, C_GREEN); lcd_fill_rect(208, 440, 96, 24, RGB565(0, 0, 255));
    dbg.magic = 0x10D15018;
    uint32_t t110 = 0, t1000 = 0, blink_until = 0, prev = 0x1F;
    uint32_t tscr = 0;
    for (;;) {
        if (ms - tscr >= 200) {                    /* live status on screen */
            tscr = ms;
            char l[24];
            const char *nm[3] = { "L1", "L2", "L3" };
            for (int i = 0; i < 3; i++) {
                int down = !((dbg.buttons >> (2 + i)) & 1);
                lcd_text(16 + i * 100, 200, nm[i], 4, down ? C_BLACK : C_WHITE, down ? C_YELLOW : C_DIM);
            }
            lcd_text(16, 260, "PRESSES", 2, C_GREY, C_BLACK);
            hex8(l, dbg.presses); l[8] = 0; lcd_text(130, 260, l, 2, C_WHITE, C_BLACK);
            lcd_text(16, 290, "CAN TX", 2, C_GREY, C_BLACK);
            hex8(l, dbg.tx); l[8] = 0; lcd_text(130, 290, l, 2, C_WHITE, C_BLACK);
            lcd_text(16, 320, "CAN RX", 2, C_GREY, C_BLACK);
            hex8(l, dbg.rx); l[8] = 0; lcd_text(130, 320, l, 2, C_WHITE, C_BLACK);
            lcd_text(16, 350, "CAN ESR", 2, C_GREY, C_BLACK);
            hex8(l, CAN_ESR); l[8] = 0; lcd_text(130, 350, l, 2, (CAN_ESR & 0x70) ? C_RED : C_GREEN, C_BLACK);
            lcd_text(16, 380, "UPTIME S", 2, C_GREY, C_BLACK);
            hex8(l, ms / 1000); l[8] = 0; lcd_text(130, 380, l, 2, C_WHITE, C_BLACK);
        }
        dbg.ms = ms; dbg.esr = CAN_ESR;
        uint32_t b = IDR(GPIOC_) & 0x1F;
        dbg.buttons = b;
        if ((prev & ~b) & 0x1F) { dbg.presses++; blink_until = ms + 150; }   /* a 1 -> 0 edge = press */
        prev = b;
        BSRR(GPIOA_) = (ms < blink_until) ? (1u << (7 + 16)) : (1u << 7);

        while (CAN_RF0R & 3u) {
            uint32_t ri = CAN_RI0R, dt = CAN_RDT0R, dl = CAN_RDL0R, dh = CAN_RDH0R;
            CAN_RF0R = 1u << 5;
            dbg.rx++;
            if (!(ri & 4u)) continue;                  /* only extended IDs */
            uint8_t d[8]; for (int i = 0; i < 4; i++) { d[i] = dl >> (8 * i); d[4 + i] = dh >> (8 * i); }
            uint32_t id = ri >> 3;
            dbg.last_rx_id = id; dbg.last_rx_dl = dl;
            on_frame(id, d, dt & 0xF);
        }
        if (lr.active && ms - lr.t > 100) long_next(); /* no acknowledge: carry on anyway */

        if (ms - t110 >= 110) { t110 = ms; static const uint8_t p[4] = { 0x05, 0x0B, 0x01, 0x01 }; can_send(CANID(N_DISP, N_CTRL, OP_WRITE, 0x6300), p, 4); }
        if (ms - t1000 >= 1000) { t1000 = ms; static const uint8_t p = 0x05; can_send(CANID(N_DISP, N_CTRL, OP_WRITE, 0x6303), &p, 1); }
    }
}

/* ---- startup ---- */
extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss;
void Reset_Handler(void)
{
    uint32_t *s = &_sidata, *d = &_sdata;
    while (d < &_edata) *d++ = *s++;
    for (d = &_sbss; d < &_ebss; ) *d++ = 0;
    main();
    for (;;) ;
}
void Default_Handler(void) { for (;;) ; }

__attribute__((section(".isr_vector"), used)) void (*const vectors[16])(void) = {
    (void (*)(void))&_estack, Reset_Handler, Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, 0, 0, 0, 0, Default_Handler, Default_Handler, 0, Default_Handler, SysTick_Handler,
};
