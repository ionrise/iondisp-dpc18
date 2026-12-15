#ifndef SYSTEM_H
#define SYSTEM_H
#include <stdint.h>
#include "stm32f2.h"

#define CHIP_NAME "STM32F205"

extern volatile uint32_t g_ms;
extern uint32_t g_hclk;                 /* core clock in Hz */
extern uint32_t g_pclk1;                /* APB1 (CAN) clock in Hz */

void clock_init_120mhz(void);           /* HSI -> PLL 120 MHz, APB1 30 MHz, APB2 60 MHz */
void systick_init(void);
static inline uint32_t millis(void) { return g_ms; }
void delay_ms(uint32_t ms);
void delay_us(uint32_t us);
void system_reset(void) __attribute__((noreturn));

void wdt_init(void);                    /* ~2 s independent watchdog (can't be stopped once on) */
static inline void wdt_kick(void) { IWDG_KR = 0xAAAAu; }

/* 20-character serial from the chip's unique ID */
void chip_serial(char out[21]);

#endif
