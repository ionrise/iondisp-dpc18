/*
 * Board pin map and GPIO helpers for the Bafang DPC18 (STM32F205RCT6, LQFP64).
 * Bare registers, no CMSIS. Pins marked CONFIRMED were verified on hardware (see docs/HW_NOTES.md).
 */
#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
#include "stm32f2.h"

typedef struct {
    volatile uint32_t MODER, OTYPER, OSPEEDR, PUPDR, IDR, ODR, BSRR, LCKR, AFR[2];
} GPIO_TypeDef;
#define GPIOA ((GPIO_TypeDef *)0x40020000u)
#define GPIOB ((GPIO_TypeDef *)0x40020400u)
#define GPIOC ((GPIO_TypeDef *)0x40020800u)
#define GPIOD ((GPIO_TypeDef *)0x40020C00u)

typedef struct { GPIO_TypeDef *port; uint8_t pin; } pin_t;

/* ---- display: 8080 bus, write-only (no RD line found) ---- */
#define LCD_DATA_PORT    GPIOB          /* CONFIRMED: D0..D15 = PB0..PB15, one write per RGB565 pixel */
#define PIN_LCD_WR       ((pin_t){GPIOC, 6})   /* CONFIRMED: write strobe, panel latches on the rising edge */
#define PIN_LCD_DC       ((pin_t){GPIOC, 8})   /* CONFIRMED: RS, low = command, high = data */
#define LCD_WIDTH        320
#define LCD_HEIGHT       480
#define LCD_MADCTL       0x48           /* CONFIRMED: portrait as mounted, origin top-left, colours correct */
#define LCD_INVERT       0              /* CONFIRMED: inversion off */
#define PIN_BACKLIGHT    ((pin_t){GPIOA, 7})   /* CONFIRMED: active high, TIM3_CH2 (AF2) for PWM */

/* ---- buttons: active low, external pull-ups ----
 * The pad has L1 L2 L3 on the left and R1 on the right. R1 is wired only to the regulator enable (no MCU pin
 * sees it), so the firmware works with three keys: L1 = UP (+), L3 = DOWN (-), L2 = the middle key, which takes
 * iondisp's POWER role (click = next screen, hold = off). */
#define PIN_BTN_L1       ((pin_t){GPIOC, 2})   /* CONFIRMED (bounces ~50 ms) */
#define PIN_BTN_L2       ((pin_t){GPIOC, 3})   /* CONFIRMED */
#define PIN_BTN_L3       ((pin_t){GPIOC, 4})   /* CONFIRMED */

/* ---- CAN1 (AF9) ---- */
#define PIN_CAN_RX       ((pin_t){GPIOA, 11})  /* CONFIRMED */
#define PIN_CAN_TX       ((pin_t){GPIOA, 12})  /* CONFIRMED (frames seen by the BESST cable) */

/* ---- battery sense: PA5 (ADC1 ch5), ratio ~16.2 measured at 35.5 V; to be calibrated ---- */
#define PIN_VBAT         ((pin_t){GPIOA, 5})
#define VBAT_ADC_CH      5

enum { GPIO_IN = 0, GPIO_OUT = 1, GPIO_AF = 2, GPIO_ANALOG = 3 };

static inline void pin_mode(pin_t p, uint32_t mode) {
    p.port->MODER = (p.port->MODER & ~(3u << (2 * p.pin))) | (mode << (2 * p.pin));
}
static inline void pin_af(pin_t p, uint32_t af) {
    volatile uint32_t *r = &p.port->AFR[p.pin >> 3];
    uint32_t sh = (p.pin & 7u) * 4u;
    *r = (*r & ~(0xFu << sh)) | (af << sh);
}
static inline void pin_speed_fast(pin_t p) { p.port->OSPEEDR |= 2u << (2 * p.pin); }
static inline void pin_set(pin_t p)   { p.port->BSRR = 1u << p.pin; }
static inline void pin_clr(pin_t p)   { p.port->BSRR = 1u << (p.pin + 16); }
static inline void pin_write(pin_t p, int v) { if (v) pin_set(p); else pin_clr(p); }
static inline int  pin_read(pin_t p)  { return (p.port->IDR >> p.pin) & 1u; }

void board_init(void);                 /* GPIO clocks, buttons, backlight off */
void board_backlight(uint8_t pct);     /* 0..100 %, PWM on PA7 */
void board_power_off(void) __attribute__((noreturn));   /* no power latch: dark screen until R1 / reset */

/* delays: system.c */
void delay_ms(uint32_t ms);
void delay_us(uint32_t us);
#endif
