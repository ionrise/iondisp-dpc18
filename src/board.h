/*
 * Board pin map and GPIO helpers for the Bafang DPC18 (STM32F205RCT6, LQFP64).
 * Bare registers, no CMSIS. Pins marked CONFIRMED were verified on hardware (see docs/HW_NOTES.md).
 */
#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>

#define REG32(a) (*(volatile uint32_t *)(a))

typedef struct {
    volatile uint32_t MODER, OTYPER, OSPEEDR, PUPDR, IDR, ODR, BSRR, LCKR, AFR[2];
} GPIO_TypeDef;
#define GPIOA ((GPIO_TypeDef *)0x40020000u)
#define GPIOB ((GPIO_TypeDef *)0x40020400u)
#define GPIOC ((GPIO_TypeDef *)0x40020800u)
#define GPIOD ((GPIO_TypeDef *)0x40020C00u)
#define RCC_AHB1ENR REG32(0x40023830u)
#define RCC_APB1ENR REG32(0x40023840u)

typedef struct { GPIO_TypeDef *port; uint8_t pin; } pin_t;

/* ---- display: 8080 bus, write-only (no RD line found) ---- */
#define LCD_DATA_PORT    GPIOB          /* CONFIRMED: D0..D15 = PB0..PB15, one write per RGB565 pixel */
#define PIN_LCD_WR       ((pin_t){GPIOC, 6})   /* CONFIRMED: write strobe, panel latches on the rising edge */
#define PIN_LCD_DC       ((pin_t){GPIOC, 8})   /* CONFIRMED: RS, low = command, high = data */
#define LCD_WIDTH        320
#define LCD_HEIGHT       480
#define LCD_MADCTL       0x48           /* CONFIRMED: portrait as mounted, origin top-left, colours correct */
#define LCD_INVERT       0              /* CONFIRMED: inversion off */
#define PIN_BACKLIGHT    ((pin_t){GPIOA, 7})   /* CONFIRMED: active high (TIM3_CH2 AF2 for PWM later) */

/* ---- buttons: active low, external pull-ups ---- */
#define PIN_BTN_L1       ((pin_t){GPIOC, 2})   /* CONFIRMED (bounces ~50 ms) */
#define PIN_BTN_L2       ((pin_t){GPIOC, 3})   /* CONFIRMED */
#define PIN_BTN_L3       ((pin_t){GPIOC, 4})   /* CONFIRMED */
/* R1 = power button: not seen on any MCU pin while the board is powered (probably the regulator enable only). */

/* ---- CAN1 (AF9) ---- */
#define PIN_CAN_RX       ((pin_t){GPIOA, 11})  /* CONFIRMED: listener syncs to an idle bus */
#define PIN_CAN_TX       ((pin_t){GPIOA, 12})

enum { GPIO_IN = 0, GPIO_OUT = 1, GPIO_AF = 2, GPIO_ANALOG = 3 };

static inline void pin_mode(pin_t p, uint32_t mode) {
    p.port->MODER = (p.port->MODER & ~(3u << (2 * p.pin))) | (mode << (2 * p.pin));
}
static inline void pin_speed_fast(pin_t p) { p.port->OSPEEDR |= 2u << (2 * p.pin); }
static inline void pin_set(pin_t p)   { p.port->BSRR = 1u << p.pin; }
static inline void pin_clr(pin_t p)   { p.port->BSRR = 1u << (p.pin + 16); }
static inline void pin_write(pin_t p, int v) { if (v) pin_set(p); else pin_clr(p); }
static inline int  pin_read(pin_t p)  { return (p.port->IDR >> p.pin) & 1u; }

/* delays: provided by the application (SysTick based ms, busy-loop us) */
void delay_ms(uint32_t ms);
void delay_us(uint32_t us);
#endif
