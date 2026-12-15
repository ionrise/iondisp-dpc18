/* board_rt.c - pins, backlight, keys and power off of the second DPC18 board (i.MX RT106x). */
#include "board.h"
#include "system.h"

static uint8_t pwm_on;

#define MUX(n)  (0x401F813Cu + 4u * (n))     /* GPIO_B0_00 .. GPIO_B1_15 mux registers, in order */
#define PAD(n)  (0x401F832Cu + 4u * (n))

/* The unknown 3-wire device on GPIO2_25 (clock), 26 (data), 27 (frame): Bafang sends these three 16-bit words
 * at start-up and nothing else we know of. Sent the same way here, in case the board needs them. */
static void serial3_word(uint16_t w) {
    GPIO2->DR_CLR = 1u << 25;
    GPIO2->DR_SET = 1u << 27;
    for (int i = 15; i >= 0; i--) {
        if (w & (1u << i)) GPIO2->DR_SET = 1u << 26; else GPIO2->DR_CLR = 1u << 26;
        delay_us(2);
        GPIO2->DR_SET = 1u << 25;
        delay_us(2);
        GPIO2->DR_CLR = 1u << 25;
    }
    GPIO2->DR_CLR = 1u << 27;
    delay_us(5);
}

void board_init(void) {
    ccm_gate_on(4, 1); ccm_gate_on(4, 2);           /* IOMUXC, IOMUXC_GPR */
    ccm_gate_on(1, 13); ccm_gate_on(0, 15); ccm_gate_on(2, 13);   /* GPIO1, GPIO2, GPIO3 */
    IOMUXC_GPR(26) = 0; IOMUXC_GPR(27) = 0; IOMUXC_GPR(28) = 0;   /* GPIO1..3, not the fast GPIO6..8 */

    /* LCD bus and control lines as plain GPIO2 outputs: D0..15, WR, RD, RS, CS, RESET */
    GPIO2->DR = (1u << 16) | (1u << 17) | (1u << 18) | (1u << 19) | (1u << 20);
    GPIO2->GDIR |= 0x001FFFFFu;
    for (int n = 0; n <= 20; n++) iomux(MUX(n), 5, 0, 0, PAD(n), n < 16 ? PAD_LCD : 0xF0B0u, 0);

    /* 3-wire device: GPIO_B1_09..11 = GPIO2_25..27, outputs low */
    GPIO2->DR_CLR = 7u << 25;
    GPIO2->GDIR |= 7u << 25;
    for (int n = 25; n <= 27; n++) iomux(MUX(n), 5, 0, 0, PAD(n), PAD_LCD, 1);

    /* keys: GPIO_SD_B0_02..04 = GPIO3_14..16 inputs with pull-ups; GPIO_AD_B0_00 = GPIO1_00 input with pull-up */
    iomux(0x401F81C4u, 5, 0, 0, 0x401F83B4u, PAD_PULLUP, 0);
    iomux(0x401F81C8u, 5, 0, 0, 0x401F83B8u, PAD_PULLUP, 0);
    iomux(0x401F81CCu, 5, 0, 0, 0x401F83BCu, PAD_PULLUP, 0);
    GPIO3->GDIR &= ~(7u << 14);
    iomux(0x401F80BCu, 5, 0, 0, 0x401F82ACu, PAD_PULLUP, 0);
    GPIO1->GDIR &= ~1u;
    /* GPIO_SD_B0_05 = GPIO3_17: output, low (as Bafang) */
    GPIO3->DR_CLR = 1u << 17;
    GPIO3->GDIR |= 1u << 17;
    iomux(0x401F81D0u, 5, 0, 0, 0x401F83C0u, PAD_PULLUP, 1);

    /* backlight off until the logo is drawn (the panel shows noise before its RAM is written); the PWM fades it in */
    GPIO2->DR_CLR = 1u << 30;
    GPIO2->GDIR |= 1u << 30;
    iomux(MUX(30), 5, 0, 0, PAD(30), PAD_OUT, 0);   /* GPIO_B1_14 = GPIO2_30 */

    serial3_word(0x0100); serial3_word(0x093A); serial3_word(0x7101);
}

int board_key_raw(int n) {
    if (n < 3) return !((GPIO3->PSR >> (14 + n)) & 1u);
    return !(GPIO1->PSR & 1u);
}

/* FLEXPWM4 submodule 2, output A on GPIO_B1_14: IPG / 64, ~1 kHz at IPG 150 MHz, active high */
#define PWM_HALF 1171
void board_backlight(uint8_t pct) {
    if (pct > 100) pct = 100;
    if (!pwm_on) {
        ccm_gate_on(4, 11);                         /* PWM4 */
        PWM_SM(2, PWM_SM_CTRL2) = (1u << 13) | (1u << 15);   /* independent outputs, run in debug */
        PWM_SM(2, PWM_SM_CTRL) = (6u << 4) | (1u << 10);     /* prescaler /64, reload every full cycle */
        PWM_SM(2, PWM_SM_INIT) = (uint16_t)(-PWM_HALF);
        PWM_SM(2, PWM_SM_VAL0) = 0;
        PWM_SM(2, PWM_SM_VAL1) = PWM_HALF - 1;
        PWM_SM(2, PWM_SM_VAL2) = (uint16_t)(-PWM_HALF);
        PWM_SM(2, PWM_SM_VAL3) = (uint16_t)(-PWM_HALF);       /* 0 % */
        PWM_SM(2, PWM_SM_OCTRL) = 0;
        PWM_SM(2, PWM_SM_DISMAP0) = 0;                       /* faults never switch the output off */
        PWM_SM(2, PWM_SM_DISMAP1) = 0;
        PWM_OUTEN |= 1u << 10;                               /* PWMA of submodule 2 */
        PWM_MCTRL |= (1u << 2);                              /* LDOK */
        PWM_MCTRL |= (1u << 10);                             /* RUN */
        iomux(0x401F81B4u, 1, 0x401F849Cu, 1, 0x401F83A4u, PAD_OUT, 0);   /* FLEXPWM4_PWMA02 */
        pwm_on = 1;
    }
    int32_t on = (int32_t)(2 * PWM_HALF) * pct / 100;
    PWM_MCTRL |= 1u << 6;                                    /* CLDOK: allow writes */
    PWM_SM(2, PWM_SM_VAL3) = (uint16_t)(-PWM_HALF + on);
    PWM_MCTRL |= 1u << 2;                                    /* LDOK */
}

void board_power_off(void) {
    board_backlight(0);
    extern void lcd_sleep(void);
    lcd_sleep();
    uint32_t t = 0;
    for (;;) {                                               /* any key held 1 s: start again */
        wdt_kick();
        delay_ms(10);
        int k = board_key_raw(0) || board_key_raw(1) || board_key_raw(2);
        t = k ? t + 10 : 0;
        if (t >= 1000) system_reset();
    }
}
