# iondisp on the second DPC18 board (NXP i.MX RT106x)

Some DPC18 displays don't have the STM32F205 board of the first unit. Bafang's file **DPC18CP13011.0, HW 1.4,
2022-05-28** (`DPC18CP13011.0-REV1-...-APP-CAN-(713Dxxx58B-C)-SW11.0-HW1.4-20220528.bin`) is NXP MCUXpresso code
for an i.MX RT1060-family chip. It brought the second unit back after the brute-force incident, so that unit's
screen runs on the NXP chip. SWD on that unit had also found an STM32F2, whose role is not known.

Everything below was read from Bafang's file: disassembled, and its start-up run in an emulator (unicorn) that
logs every register write. Nothing here has been checked on the hardware yet.

## Bafang's file format (display, new format)
32-byte header, then the image that the updater writes at 0x60080000:

| bytes | value | |
|---|---|---|
| 0-4 | `03 50 83 00 40` | product code `03 50`, `0x80 \| 3` = display, new format |
| 5-11 | 0 | |
| 12-15 | `00 00 64 80` | not the plain payload length (0x36480); `tools/mkbafang.py` copies it unchanged |
| 16-17 | CRC-16/XMODEM of the payload, big-endian | BESST checks it |
| 18-31 | 0 | |

Earlier test files began `08 42 83` (the DPC245's code), and the DPC18's updater never took them.

## Memory and boot
- The app is at 0x60080000 (FlexSPI XIP), vector table first, SP 0x20020000. Bafang's updater sits below it.
- At reset the app sets FlexRAM: GPR17 = 0x55AFFA55, GPR16 = 0x00200007, which gives ITCM 128 KB, DTCM 128 KB and OCRAM 256 KB.
- Watchdogs: WDOG1/2 power-down counters off; RTWDOG unlocked, TOVAL 0xFFFF, disabled with UPDATE set.

## Handing over to the updater (how BESST updates the display)
BESST sends `05194000 # 03 50 03 00` (BESST to display, op 1, cmd 0x4000, with the file's header bytes 0-2).
Bafang's app checks the four bytes, writes **EEPROM byte 0 = 0x00**, and resets. The updater then stays
active and takes the file. **Any replacement app must do the same,** or the display can't be updated again
without opening it.

## Pins
| function | pins |
|---|---|
| LCD data D0-D15 | GPIO_B0_00..15 (FLEXIO2_00..15 / GPIO2_IO00..15) |
| LCD WR, RD | GPIO_B1_00, GPIO_B1_01 (FLEXIO2_16/17 / GPIO2_IO16/17) |
| LCD RS (low = command), CS (low), RESET | GPIO2_IO18, GPIO2_IO19, GPIO2_IO20 (GPIO_B1_02..04) |
| CAN | FLEXCAN2 TX GPIO_AD_B0_02, RX GPIO_AD_B0_03 (daisy 1) |
| backlight | FLEXPWM4 PWMA2 on GPIO_B1_14, ~1 kHz, active high |
| EEPROM 24C04 | LPI2C3 SDA GPIO_AD_B1_06, SCL GPIO_AD_B1_07 (open drain), I2C 0x50/0x51 |
| debug UART | LPUART1 GPIO_AD_B0_12/13 |
| unknown 3-wire device | GPIO2_IO25 clock, 26 data, 27 frame (GPIO_B1_09..11); start-up words 0x0100, 0x093A, 0x7101 |
| inputs with pull-ups | GPIO3_IO14..16 (GPIO_SD_B0_02..04), GPIO1_IO00 (GPIO_AD_B0_00); Bafang times a long press on GPIO3_14 |
| output, low | GPIO3_IO17 (GPIO_SD_B0_05) |
| ADC | ADC1 channels 5, 4, 3, through ADC_ETC |

## Panel: ST7796S, 320 x 480
Bafang's init, in order: `11`, `F0 C3`, `F0 96`, `36 C8`, `3A 55`, `B4 01`, `B7 C6`,
`E8 40 8A 00 00 29 19 A5 33`, `C2 A7`, `C5 19`, `E0 00 13 18 04 0F 06 3A 56 4D 03 0A 06 30 3E 0F`,
`E1 00 13 18 01 11 06 38 34 4D 06 0D 0B 31 37 0F`, `F0 3C`, `F0 69`, `29`.
Reset: low 10 ms, then high for 120 ms. FlexIO MCULCD runs at 30 MHz.

## EEPROM (512 bytes)
Bafang uses byte 0 (the updater flag), 0x01-0x8D (settings) and 0xB5-0x15F (a table of 10 x 17 bytes).
iondisp writes only from 0x180: its settings at 0x180, and the odometer at 0x1F0.

## The iondisp RT build (`make rt`)
- `rt/` holds the platform layer: startup, tick, EEPROM, CAN, LCD, keys, backlight, ADC and settings. Everything
  else is the shared `src/` code. `rt/` headers shadow the STM32 ones (`-I-`).
- Output: `build/rt/DPC18_iondisp_rt.bin`, which BESST loads like a Bafang display file.
- Clocks: the core and flash keep what the updater set up. CAN and I2C run from the 24 MHz oscillator; SysTick
  uses its 100 kHz reference. The core clock is measured and shown on the INFO page.
- The LCD bus is bit-banged on GPIO2, not FlexIO.
- The error log and the controller profile live in RAM only, since the EEPROM has no room for them.
- **Safety net:** each of these hands the display back to Bafang's updater (EEPROM byte 0 = 0, reset), so
  loading Bafang's own file through BESST always brings it back:
  - BESST's request `05194000 # 03 50 03 00`;
  - any fault;
  - the RTWDOG (4 s) firing;
  - 3 starts in a row without 20 s of clean running;
  - two keys held for 2 s at power-on.

## Not known yet
- Which input line is which key (GPIO3_14 = POWER, 15 = UP, 16 = DOWN is a guess). The INFO page shows the raw lines as `Kxxxx`.
- Which ADC channel is the battery (5 is a guess), and the divider. INFO shows channels 3, 4 and 5 as `A ...`.
- What the 3-wire device on GPIO2_25..27 is.
- What the STM32F2 on this board does.

## Found on the hardware (2026-12-15)
- **Panel:** MADCTL 0x48 (Bafang's 0xC8 drew upside down here) and INVON (colours were inverted).
- **Time base:** GPT1 at 1 MHz from the 24 MHz crystal. The M7 cycle counter can stay locked, so waits never depend on it.
- **CAN (FlexCAN2):**
  - Clock as Bafang: PLL3 / 6 / 4 = 20 MHz, CLKSRC 0, PRESDIV 5 x 16 tq = 250 kbit/s.
  - With CAN_CLK_SEL 2 the LPUART1 gate (CCGR5 CG12) must be on (NXP SDK check CAN_CLOCK_CHECK_NO_AFFECTS).
  - The message RAM must be cleared with MCR[RFEN] off; with the FIFO on, writing MB0-5 is a bus fault.
  - A bus fault during can_init is caught: the app runs without CAN and shows why.
- **Keys:** a matrix scanned with GPIO3_17, one phase per 10 ms (the keys on GPIO3_17 go through an RC and need
  milliseconds to settle; at 20 us LIGHT read as DOWN and I as UP).

  | line | key to ground | key to GPIO3_17 |
  |------|---------------|-----------------|
  | GPIO3_14 | POWER | - |
  | GPIO3_15 | DOWN (-) | LIGHT |
  | GPIO3_16 | UP (+) | I |

  All lines are active low. On BESST power the POWER line stays low; on battery it works.
- **Battery voltage:** VBAT CAL default 80250 (1.5x the first board's).
- **Backlight:** stays off until the logo is drawn; otherwise the panel shows noise for a moment.
