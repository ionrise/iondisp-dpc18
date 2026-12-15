/*
 * system_rt.c - tick, delays, watchdog, reset, serial number and the safety net of the RT build.
 *
 * Clocks: the app keeps whatever clocks Bafang's updater left running (the core and the FlexSPI flash it
 * executes from). Peripherals that need a known rate take it from the 24 MHz oscillator instead:
 * CAN, I2C, and the SysTick reference (100 kHz on this chip family). The core clock is only measured.
 *
 * Safety net: with Bafang's updater in front, the only way to load firmware is BESST asking the running app
 * to hand over (CAN 05194000 # 03 50 03 00 -> EEPROM byte 0 = 0, reset). If this app crashed before it could
 * answer, the display could only be recovered by opening it. So:
 *  - every fault handler hands over to the updater;
 *  - the RTWDOG runs from the start (4 s); a watchdog reset is detected at the next start and hands over too;
 *  - a start counter in an SNVS register (kept over warm resets) hands over after 3 starts that never
 *    reached safety_app_ok() (about 20 s of clean running);
 *  - two keys held at power-on for 2 s hand over on request.
 * Loading Bafang's own file through BESST then brings the stock firmware back.
 */
#include "system.h"
#include "board.h"
#include "eeprom.h"
#include "lcd.h"
#include <stdio.h>

uint32_t g_hclk = 396000000u, g_pclk1 = 24000000u;

#define BOOTCNT_MAGIC 0x10D10000u           /* upper half: magic, lower: count */
#define BOOTCNT       SNVS_LPGPR(7)

/* ---- time base: GPT1 free-running at 1 MHz from the 24 MHz crystal (no interrupt, no CCM root involved).
 * If it doesn't count, SysTick on its 100 kHz reference takes over; delays never depend on the core's cycle
 * counter (it can be locked on the M7), so a missing clock can't hang a wait forever. ---- */
#define GPT_CR  REG32(0x401EC000u)
#define GPT_PR  REG32(0x401EC004u)
#define GPT_CNT REG32(0x401EC024u)
static uint8_t gpt_ok;
static volatile uint32_t tick_ms;            /* SysTick fallback */
void SysTick_Handler(void) { tick_ms++; }

static void gpt_init(void) {
    ccm_gate_on(1, 10); ccm_gate_on(1, 11);  /* GPT1, GPT1 serial */
    GPT_CR = 0;
    GPT_CR = 1u << 15;                       /* software reset */
    for (uint32_t t = 0; t < 100000u && (GPT_CR & (1u << 15)); t++) {}
    GPT_PR = (11u << 12) | 1u;               /* 24 MHz / 12 / 2 = 1 MHz */
    GPT_CR = (5u << 6) | (1u << 10) | (1u << 9) | (1u << 1) | (1u << 2) | (1u << 3);   /* crystal, EN_24M, FRR, ENMOD, DBG/WAIT */
    GPT_CR |= 1u;
    uint32_t c0 = GPT_CNT;
    for (volatile uint32_t t = 0; t < 200000u && GPT_CNT - c0 < 20u; t++) {}
    gpt_ok = GPT_CNT - c0 >= 20u;
}

uint32_t micros(void) { return gpt_ok ? GPT_CNT : tick_ms * 1000u; }

uint32_t millis(void) {
    if (!gpt_ok) return tick_ms;
    static uint32_t last, ms, rem;
    uint32_t c = GPT_CNT, d = c - last;
    last = c; rem += d; ms += rem / 1000u; rem %= 1000u;
    return ms;
}

void cyc_init(void) {
    DEMCR |= 1u << 24;
    REG32(0xE0001FB0u) = 0xC5ACCE55u;        /* DWT lock access (M7) */
    DWT_CYCCNT = 0; DWT_CTRL |= 1u;
    gpt_init();
}

void systick_init(void) {
    if (!gpt_ok) {                           /* fallback: SysTick on its 100 kHz reference */
        SYST_CSR = 0; SYST_RVR = 100u - 1u; SYST_CVR = 0; SYST_CSR = 3;
        return;
    }
    uint32_t c0 = DWT_CYCCNT, t0 = micros();
    while (micros() - t0 < 10000u) {}
    uint32_t hz = (DWT_CYCCNT - c0) * 100u;  /* 0 if the cycle counter stays locked: then the default stays */
    if (hz > 20000000u && hz < 1100000000u) g_hclk = hz;
}

void delay_ms(uint32_t ms) { while (ms--) delay_us(1000); }

void delay_us(uint32_t us) {
    if (gpt_ok) { uint32_t t0 = GPT_CNT; while (GPT_CNT - t0 < us) {} return; }
    for (volatile uint32_t n = us * 200u; n; n--) {}          /* no timer: a rough busy loop, but it ends */
}

void system_reset(void) {
    dsb();
    SCB_AIRCR = 0x05FA0004u;                /* SYSRESETREQ */
    dsb();
    for (;;) {}
}

/* RTWDOG, not WDOG1: WDOG1 can't be switched off once enabled, and it would keep resetting Bafang's updater
 * after a hand-over. RTWDOG is left with UPDATE set, so the updater's start-up code can turn it off. */
static void rtwdog_unlock(void) {
    if (RTWDOG_CS & (1u << 13)) RTWDOG_CNT = 0xD928C520u;
    else { RTWDOG_CNT = 0xC520u; RTWDOG_CNT = 0xD928u; }
    for (uint32_t t = 0; t < 10000u && !(RTWDOG_CS & (1u << 11)); t++) {}   /* ULK */
}

void wdt_init(void) {
    irq_disable();
    rtwdog_unlock();
    RTWDOG_TOVAL = 500u;                    /* LPO 32 kHz / 256 = 125 Hz: 4 s */
    RTWDOG_CS = (1u << 13) | (1u << 12) | (1u << 8) | (1u << 7) | (1u << 5);   /* CMD32EN, PRES, LPO, EN, UPDATE */
    irq_enable();
    for (uint32_t t = 0; t < 100000u && !(RTWDOG_CS & (1u << 10)); t++) {}     /* RCS */
}

void wdt_kick(void) { RTWDOG_CNT = 0xB480A602u; }

void chip_serial(char out[21]) {
    ccm_gate_on(2, 6);                      /* OCOTP */
    uint32_t w[3] = {OCOTP_CFG1, OCOTP_CFG0, 0};
    w[2] = (w[0] ^ w[1]) << 16;
    static const char hx[] = "0123456789ABCDEF";
    for (int i = 0; i < 20; i++) out[i] = hx[(w[i / 8] >> (28 - 4 * (i % 8))) & 15u];
    out[20] = 0;
}

void enter_updater(void) {
    irq_disable();
    static const uint8_t zero = 0;
    for (int i = 0; i < 3; i++) {           /* a few tries: this is the only way back to BESST */
        uint8_t v = 0xFF;
        if (eeprom_write(EE_BOOTFLAG, &zero, 1) == 0 && eeprom_read(EE_BOOTFLAG, &v, 1) == 0 && v == 0) break;
        eeprom_init();
    }
    BOOTCNT = 0;
    system_reset();
}

/* ---- clock tree, read back from the CCM ---- */
static uint32_t pll_sys_hz(void) {
    uint32_t r = REG32(0x400D8030u);
    if (r & (1u << 16)) return 24000000u;                    /* bypassed */
    return (r & 1u) ? 528000000u : 480000000u;
}
static uint32_t pfd_hz(uint32_t base_hz, unsigned n) {
    uint32_t frac = (REG32(0x400D8100u) >> (8u * n)) & 0x3Fu;
    return frac ? (uint32_t)((uint64_t)base_hz * 18u / frac) : 0;
}
uint32_t clk_ahb_hz(void) {
    uint32_t cbcdr = REG32(0x400FC014u), cbcmr = REG32(0x400FC018u), f;
    if (cbcdr & (1u << 25)) {                                /* periph_clk2 */
        uint32_t sel = (cbcmr >> 12) & 3u;
        f = sel == 0 ? 480000000u : sel == 1 ? 24000000u : pll_sys_hz();
        f /= ((cbcdr >> 27) & 7u) + 1u;
    } else {
        uint32_t sel = (cbcmr >> 18) & 3u;
        if (sel == 0) f = pll_sys_hz();
        else if (sel == 1) f = pfd_hz(pll_sys_hz(), 2);
        else if (sel == 2) f = pfd_hz(pll_sys_hz(), 0);
        else {
            uint32_t arm = REG32(0x400D8000u);
            f = (arm & (1u << 16)) ? 24000000u : 12000000u * (arm & 0x7Fu);
            f /= (REG32(0x400FC010u) & 7u) + 1u;
        }
    }
    return f / (((cbcdr >> 10) & 7u) + 1u);
}
uint32_t clk_ipg_hz(void) { return clk_ahb_hz() / (((REG32(0x400FC014u) >> 8) & 3u) + 1u); }

/* ---- diagnostics ---- */
#define STAGE   SNVS_LPGPR(6)               /* 0xA5A5xxyy: yy = last stage, xx = 1 when it ended in a fault */
uint8_t g_lcd_ready;
static const char *const stage_name[] = {
    "BOOT", "BOARD", "TIMER", "LCD", "LOGO", "ADC", "CAN", "LINK", "FADE", "KEYS", "BACKLIGHT", "LOOP", "MENU",
};
#define N_STAGES (int)(sizeof stage_name / sizeof stage_name[0])
static uint8_t prev_stage = 0xFF, prev_fault, prev_wdog;

static void show_line(int y, const char *s, uint16_t c) {
    if (!g_lcd_ready) return;
    lcd_fill_rect(0, y, LCD_WIDTH, 18, C_BLACK);
    lcd_text(4, y + 1, s, 2, c, C_BLACK);
}

void stage(int n) {
    STAGE = 0xA5A50000u | (uint32_t)(n & 0xFF);
    char b[32];
    snprintf(b, sizeof b, "%d %s", n, n < N_STAGES ? stage_name[n] : "?");
    (void)b;                /* the step is kept for the fault/hang report only; nothing drawn in normal use */
}

static void hold_15s(void) {
    for (int i = 0; i < 1500; i++) { wdt_kick(); delay_us(10000); }
}

/* shown after lcd_init(): what ended the previous start (a watchdog reset after a hang) */
void safety_report(void) {
    if (!prev_wdog) return;
    char b[40];
    lcd_clear(C_BLACK);
    show_line(150, "HANG (WATCHDOG)", C_RED);
    snprintf(b, sizeof b, "IN %d %s", prev_stage, prev_stage < N_STAGES ? stage_name[prev_stage] : "?");
    show_line(180, b, C_WHITE);
    show_line(240, "BACK TO UPDATER", C_GREY);
    hold_15s();
    enter_updater();
}

/* every fault ends here, with the stacked frame: show it, then back to the updater */
__attribute__((used)) void fault_c(uint32_t *frame) {
    extern volatile uint8_t g_can_trap;
    extern void can_trap_resume(void);
    if (g_can_trap) {                                   /* a bus fault while starting CAN: carry on without CAN */
        g_can_trap = 0;
        REG32(0xE000ED28u) = 0xFFFFFFFFu;               /* clear CFSR, HFSR */
        REG32(0xE000ED2Cu) = 0xFFFFFFFFu;
        frame[6] = (uint32_t)can_trap_resume & ~1u;
        frame[7] = 1u << 24;                            /* xPSR: Thumb */
        return;                                         /* exception return into can_trap_resume */
    }
    uint32_t cfsr = REG32(0xE000ED28u), hfsr = REG32(0xE000ED2Cu), bfar = REG32(0xE000ED38u), icsr = SCB_ICSR;
    uint32_t st = STAGE;
    STAGE = st | 0x100u;
    if (g_lcd_ready) {
        char b[40];
        lcd_fill_rect(0, 120, LCD_WIDTH, 200, C_BLACK);
        snprintf(b, sizeof b, "FAULT %lu IN %lu", (unsigned long)(icsr & 0x1FFu), (unsigned long)(st & 0xFFu));
        show_line(130, b, C_RED);
        snprintf(b, sizeof b, "PC %08lX", (unsigned long)frame[6]); show_line(160, b, C_WHITE);
        snprintf(b, sizeof b, "LR %08lX", (unsigned long)frame[5]); show_line(185, b, C_WHITE);
        snprintf(b, sizeof b, "CFSR %08lX", (unsigned long)cfsr); show_line(210, b, C_WHITE);
        snprintf(b, sizeof b, "HFSR %08lX", (unsigned long)hfsr); show_line(235, b, C_WHITE);
        snprintf(b, sizeof b, "BFAR %08lX", (unsigned long)bfar); show_line(260, b, C_WHITE);
        hold_15s();
    }
    eeprom_init();
    enter_updater();
}

__attribute__((naked)) void fault_handler(void) {
    __asm volatile(
        "tst lr, #4\n"
        "ite eq\n"
        "mrseq r0, msp\n"
        "mrsne r0, psp\n"
        "b fault_c\n");
}

static void watchdogs_off(void) {
    WDOG1_WMCR = 0;                         /* power-down counters off */
    WDOG2_WMCR = 0;
    irq_disable();
    rtwdog_unlock();
    RTWDOG_TOVAL = 0xFFFFu;
    RTWDOG_CS = (RTWDOG_CS & ~(1u << 7)) | (1u << 5) | (1u << 13);   /* EN off, UPDATE, CMD32EN */
    irq_enable();
}

void safety_boot(void) {
    cyc_init();                                         /* time base first: delays below rely on it */
    watchdogs_off();
    ccm_gate_on(5, 15); ccm_gate_on(5, 14);             /* SNVS LP/HP */
    uint32_t cause = SRC_SRSR;
    SRC_SRSR = cause;                                   /* write 1 to clear */
    eeprom_init();
    uint32_t c = BOOTCNT, sv = STAGE;
    int ours = (c >> 16) == (BOOTCNT_MAGIC >> 16);        /* set by an earlier start of this app */
    if ((sv >> 16) == 0xA5A5u) { prev_stage = (uint8_t)sv; prev_fault = (sv >> 8) & 1u; }
    if (ours && (cause & 0x80u)) prev_wdog = 1;           /* our RTWDOG fired: the app hung; reported on screen */
    c = ours ? (c & 0xFFFFu) + 1u : 1u;
    if (c >= 4u) enter_updater();                       /* 3 starts in a row never ran clean */
    BOOTCNT = BOOTCNT_MAGIC | c;
    wdt_init();                                         /* from here on a hang ends in the updater */
}

void safety_app_ok(void) { BOOTCNT = BOOTCNT_MAGIC; }
