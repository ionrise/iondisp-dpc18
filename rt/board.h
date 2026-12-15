/*
 * board.h for the second DPC18 board (NXP i.MX RT1060 family). Same interface as src/board.h (STM32F205);
 * the RT build puts rt/ ahead of src/ in the include path, so the shared code gets this one.
 *
 * Pin map, read from Bafang's own firmware for this board (DPC18CP13011.0, HW 1.4; docs/RT_PORT.md):
 *   LCD 8080 bus, 16 bit:  D0..D15 = GPIO_B0_00..15 (GPIO2_IO00..15), WR = GPIO_B1_00 (GPIO2_IO16),
 *                          RD = GPIO_B1_01 (GPIO2_IO17), RS = GPIO2_IO18, CS = GPIO2_IO19, RESET = GPIO2_IO20.
 *                          Panel ST7796S, 320 x 480. Bafang drives the bus with FlexIO2; here it is bit-banged.
 *   CAN:                   FLEXCAN2, TX = GPIO_AD_B0_02, RX = GPIO_AD_B0_03.
 *   Backlight:             FLEXPWM4 PWMA2 on GPIO_B1_14, active high.
 *   EEPROM 24C04:          LPI2C3, SDA = GPIO_AD_B1_06, SCL = GPIO_AD_B1_07 (I2C address 0x50/0x51).
 *   Keys (guess, see buttons_rt.c): GPIO3_IO14..16 (GPIO_SD_B0_02..04) with pull-ups; GPIO1_IO00 input.
 *   Battery: ADC1 channels 3, 4, 5 are sampled by Bafang; which one is the battery is not known yet.
 */
#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
#include "rt1062.h"

#define LCD_WIDTH        320
#define LCD_HEIGHT       480
#define LCD_MADCTL       0x48           /* MX, BGR: upright on the hardware (Bafang's 0xC8 came out upside down) */
#define LCD_INVERT       1              /* this panel shows inverted colours without INVON */

#define VBAT_ADC_CH      5

void board_init(void);                 /* pins, clocks gates, backlight off */
void board_backlight(uint8_t pct);     /* 0..100 %, FLEXPWM4 */
void board_power_off(void) __attribute__((noreturn));
int  board_key_raw(int n);             /* 0..3: GPIO3_14, 15, 16, GPIO1_00; 1 = pressed (low) */

void delay_ms(uint32_t ms);
void delay_us(uint32_t us);
#endif
