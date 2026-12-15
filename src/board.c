/* board.c - DPC18 GPIO setup, backlight PWM, power off. */
#include "board.h"
#include "system.h"

static uint8_t pwm_on;

void board_init(void) {
    RCC_AHB1ENR |= (1u << 0) | (1u << 1) | (1u << 2);  /* GPIOA, GPIOB, GPIOC */
    pin_clr(PIN_BACKLIGHT); pin_mode(PIN_BACKLIGHT, GPIO_OUT);
    pin_mode(PIN_BTN_L1, GPIO_IN); pin_mode(PIN_BTN_L2, GPIO_IN); pin_mode(PIN_BTN_L3, GPIO_IN);
}

/* TIM3_CH2 on PA7, 1 kHz. Timer clock = 2 x APB1. */
void board_backlight(uint8_t pct) {
    if (pct > 100) pct = 100;
    if (!pwm_on) {
        RCC_APB1ENR |= 1u << 1;                         /* TIM3 */
        uint32_t tclk = g_pclk1 * (g_pclk1 == g_hclk ? 1u : 2u);
        TIM3_PSC = tclk / 100000u - 1u;                 /* 100 kHz */
        TIM3_ARR = 99;                                  /* 1 kHz, 1 % steps */
        TIM3_CCMR1 = (6u << 12) | (1u << 11);           /* CH2 PWM1, preload */
        TIM3_CCER = 1u << 4;                            /* CH2 on */
        TIM3_EGR = 1;
        TIM3_CR1 = 1u | (1u << 7);
        pin_af(PIN_BACKLIGHT, 2);
        pin_mode(PIN_BACKLIGHT, GPIO_AF);
        pwm_on = 1;
    }
    TIM3_CCR2 = pct;
}

void board_power_off(void) {
    /* The display has no power latch the MCU controls (R1 switches the regulator in hardware), so "off" is:
     * backlight off, panel asleep, CPU waiting for a reset (R1 again, or the bus power going away). */
    board_backlight(0);
    pin_mode(PIN_BACKLIGHT, GPIO_OUT); pin_clr(PIN_BACKLIGHT);
    extern void lcd_sleep(void);
    lcd_sleep();
    /* any of the three keys held 1 s wakes it again (a reset, so it starts clean) */
    uint32_t t = 0;
    for (;;) {
        wdt_kick();
        delay_ms(10);
        int k = !pin_read(PIN_BTN_L1) || !pin_read(PIN_BTN_L2) || !pin_read(PIN_BTN_L3);
        t = k ? t + 10 : 0;
        if (t >= 1000) system_reset();
    }
}
