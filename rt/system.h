/* system.h for the RT build: same interface as src/system.h (STM32F205), plus the Bafang updater hand-over. */
#ifndef SYSTEM_H
#define SYSTEM_H
#include <stdint.h>
#include "rt1062.h"

#define CHIP_NAME "i.MX RT106x"

extern uint32_t g_hclk;                 /* core clock in Hz, measured at start-up */
extern uint32_t g_pclk1;                /* unused on the RT (CAN runs from the 24 MHz oscillator) */

void systick_init(void);                /* time base: GPT1 at 1 MHz from the 24 MHz crystal; measures the core clock */
uint32_t millis(void);
uint32_t micros(void);
void delay_ms(uint32_t ms);
void delay_us(uint32_t us);
void system_reset(void) __attribute__((noreturn));

void wdt_init(void);                    /* RTWDOG, 4 s */
void wdt_kick(void);

void chip_serial(char out[21]);

/* Hand the display back to Bafang's resident updater, exactly as Bafang's own app does on BESST's request:
 * EEPROM byte 0 = 0, then a reset. The updater then stays and BESST can load any file (Bafang's or ours). */
void enter_updater(void) __attribute__((noreturn));

/* start-up safety: call first thing in main(); app_ok() once the app has run cleanly for a while */
void cyc_init(void);
void safety_boot(void);
/* start-up diagnostics: stage() names the step about to run (kept over a warm reset, shown on screen once the
 * LCD works); safety_report() shows what killed the previous start, if anything, then hands over */
void stage(int n);
/* bus clocks as the CCM is set now (this app inherits them from Bafang's updater; it sets none itself) */
uint32_t clk_ahb_hz(void);
uint32_t clk_ipg_hz(void);
void safety_report(void);
extern uint8_t g_lcd_ready;
void safety_app_ok(void);
#endif
