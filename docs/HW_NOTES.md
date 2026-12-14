# DPC18 hardware identification (2026-12-14)

## Chip
- DBGMCU_IDCODE 0x200F6411: dev 0x411 = STM32F20x/F21x, rev 0x200F.
- CPUID 0x412FC230: Cortex-M3 r2p0, as on a genuine F2.
- ROM table PIDR: JEP106 0x20 (STMicro), part 0x411. Looks like a **genuine ST STM32F2** (F205 or F207), not a clone.
- SRAM: 0x2001FFF0 readable, 0x2002xxxx bus error => **128 KB** (112+16). That rules out F205RB/RC; it is one of xE/xF/xG => **flash 512 KB, 768 KB or 1 MB**.
  The flash size register 0x1FFF7A22 and UID 0x1FFF7A10 are blocked (system memory is locked under RDP1 + debug). Still needed: the chip marking (package, F205 vs F207, flash letter).
- FSMC regs at 0xA0000000 read 0 (reset/clock off), so FSMC presence is not proven yet.

## Protection
- FLASH_OPTCR 0x0FFF002D: **RDP byte 0x00 => Level 1**, WRP none, BOR off, WDG_SW=1.
- Flash 0x08000000 and system memory 0x1FFF0000 aren't readable over SWD. **The original firmware can't be backed up over SWD.**
  Going to RDP 0 mass-erases the flash (irreversible). Not done.
- DHCSR 0x00090001 = S_LOCKUP: the core is locked up (F2 RDP1 blocks flash for the CPU too once a debugger is attached). A power cycle without SWD attached recovers it.

## Clues from the SRAM dump (C:\Users\honza\Documents\dpc18_backup\sram_dump_lockup.bin, 128 KB)
- Version string at 0x200018BA: `DPC18.C1.2723P1V7120010`.
- Code pointers into 0x0801xxxx and 0x0802xxxx (e.g. 0x080204FA): an app probably starts at **0x08020000** (sector 5), with a bootloader in sectors 0-4 (128 KB).
- RCC/GPIO were at reset values during the dump (the core locked up before init), so there is **no pinout from registers yet**.

## Next ideas
1. Power-cycle the display WITHOUT SWD attached so the stock firmware runs, then HOTPLUG-attach and read RCC enables, GPIOA..I MODER/OTYPER/PUPDR/AFRL/AFRH/ODR, FSMC BCR/BTR, TIMx, USART BRR/CR1. Peripheral config survives the core lockup, so this gives the full stock pinout (LCD bus, backlight PWM, UART/CAN, buttons, ADC).
2. Get the stock firmware from Bafang update files (BESST/.bin), if any can be found, as a substitute backup.

## Update after the RDP unlock (same day, the user approved: "as on lcd8")
- RDP set to 0xAA (Level 0) with CubeProgrammer `-ob RDP=0xAA` (14.7 s). The flash was mass-erased; **the stock firmware is gone**. Verified: 0x08000000-0x0803FFFF all 0xFF.
- Flash size register 0x1FFF7A22 = 0x0100 => **256 KB**. UID (0x1FFF7A10) = 00460028 33304715 38343436.
- Pin scan: only PA, PB, PC, PD2 and PH0/1 exist => **LQFP64** => **STM32F205RCT6** (256 KB flash; 96 KB SRAM guaranteed, though the die answers to 128 KB / 1 MB). No FSMC on 64-pin, so the TFT is bit-banged or on SPI.
- Pull scan (tools/f2pinscan.tcl, display powered only from ST-Link 3.3 V):
  PA floating 0 1 2 3 5 8 9 10 12 15 | HIGH 6 11 | LOW 4 7
  PB all floating (16-bit TFT data bus candidate)
  PC floating 6 7 8 9 11 12 13 | HIGH 0 1 2 3 4 10 | LOW 5 14 15
  PD2 floating; PH0/1 floating (HSE crystal?)

## Pins found
| Pin | Function | How found |
|---|---|---|
| PA7 | **Backlight enable**, active high, external pull-down. Can be TIM3_CH2 AF2 (also TIM1_CH1N / TIM8_CH1N / TIM14_CH1) for PWM dimming | driving PA4+PA7+PC5 high lit it; PA7 alone keeps it lit |
| PA13/PA14 | SWDIO/SWCLK | |
| PH0/PH1 | probably HSE crystal | floating in the scan |
Pull-ups alone on all floating pins did NOT light the backlight.
Scripts: tools/f2pinscan.tcl (pull scan), f2hold.tcl (hold pulls), f2drive.tcl (drive/release outputs).

## TFT and blind probe (2026-12-14, later)
- Panel markings: FPC "PV0365B HX"; label "S-03500-10H", "20210E04", "BSC035HVI1000-5700". No datasheet found online.
  "035HVI" suggests a 3.5" HVGA 320x480 IPS; "HX" suggests a Himax controller (HX8357-class, which can do 8080 16-bit or SPI).
- Read-strobe probe (tools/f2rdhunt.tcl, f2rdhunt3.tcl): all 26 candidates (PA0-6,8-10,15, PC0-13, PD2) high, then 1, 2 or 3 low at a time.
  PB0-15 NEVER stopped following the pulls. Also tried with PC14/PC15 high, bench supply on, and after pressing POWER. No hit.
- ADC scan (tools/f2adcscan.tcl, VDDA 3.305 V, bench supply on): PA5 = 2.19 V (likely the battery divider; voltage unknown),
  PA6 3.27 V, PC0-PC4 3.30 V, PB0/PB1 0 V, PA7 0.36 V and PC5 0.37 V (pull-downs), PA0-4 ~1.0-1.3 V (floating, left-over charge).
## Working guesses
- PC0-PC4 held high = the 5 buttons (+, -, i, light, power) with pull-ups.
- PA11 high / PA12 floating = CAN RX/TX via transceiver (DP C18.**C1** = CAN version).
- PA5 = battery voltage divider (as on the LCD8H).
- PC10 / PA6 high: unknown (UART RX? SPI MISO?).

## More (later the same day)
- Bench supply 35.5 V: PA4 = 1.33 V (ratio 26.7) or PA5 = 2.19 V (ratio 16.2), one of them is probably the battery divider.
- The two SOIC-8 chips on the flex side are MP9486A (100 V buck, battery -> logic) and MP2307DN (3 A buck, likely 5 V USB). No SPI flash or CAN chip on that side.
- TFT flex: 22 pins, so SPI (or at most an 8-bit bus).
- RAM probe (probe/probe.c, run with probe/run.tcl): all free pins as inputs with pull-down; for every SCK, SDA, CS (incl. none), DC
  it sent read ID 0x04 / read status 0x09 and watched every pin during 33 read clocks. 3,263,400 tests, **0 hits**.
  So either the panel's read-back isn't wired (common on SPI panels), it's in reset (RST floating and pulled low by the idle pull-down),
  or it has no power. Next: a write-only visual test (sleep out + display on gives visible noise), or trace the flex pins from a photo of the MCU side.

## TFT bus FOUND (write-only search, 13 rounds of display-off halving)
- 44-pin flex, 8080 parallel, 16-bit. **Data D0-D15 = PB0-PB15** (assumed in order; confirmed by the colour test).
- **WR = PA0, RS (D/C) = PC6, CS = PC8**, all active low. RD: not found (read-back never answered: tied or on an untested pin).
- Panel memory row 0 is at the BOTTOM of the screen as mounted (a strip drawn at row 0 showed at the bottom).
- Probe sources: probe/wr.c (sweep + jobs), probe/runwr.tcl (`round lo hi`), probe/lcdtest.c (clean init + RGB bands).

## TFT bring-up status (end of first session)
- Commands that WORK on WR PA0 / RS PC6 / CS PC8, byte on PB0-7: 0x28 display off, 0x29 display on, 0x21 inversion on, 0x11 sleep out (dup), 0x01 soft reset (flash).
- Do NOT work / no visible effect: 0x2C memory write + fill (any data, any PB bit as D2), 0x36 MADCTL 0xC0, 0x23 all pixels on ("more solid noise"),
  HX8357-D / ST7796S / ILI9481 init sequences followed by fills.
- D2 is not on PA4/PA5/PC14/PC15 and not on any held-high control pin; a PB-permutation hunt found nothing.
- Open hypotheses: (a) D1/D2 wired off-PB or permuted; (b) panel strapped for RGB-interface display data (commands work, GRAM never shown);
  (c) controller needs a vendor init we haven't tried. A stock DPC18 dump (endless-sphere thread asks for one) would answer it.
- probe/raw.c + probe/runraw.tcl: raw bus runner (types 0 cmd, 1 data, 2 delay, 3 repeat, 4/5 extra pin high/low).

## TFT, later the same day
- RS vs CS can't be told apart from commands (both low during a command write). Tried both: RS=PC6/CS=PC8 and RS=PC8/CS=PC6.
- With RS=PC8/CS=PC6 + reset/sleep-out/inversion/0x3A/window/fill, the image changed from speckle noise to vertical stripes
  (rows identical). But a later half-0x0000/half-0xFFFF write changed nothing, so pixel data landing is NOT proven.
- ST7796S and ILI9488 inits (corrected pins): no change. The 0x00-0xFF "white" was only 0x21 inversion.
- endless-sphere thread (DP C18.C1.0 dump request, Aug 2026): 3 posts, no dump.
- Recommended next: capture the stock init with a logic analyser on a WORKING DPC18 (RDP doesn't matter for that):
  PB0-7, PA0 (WR), PC6, PC8 at power-up. Gives the controller init and the RS/CS roles directly.
- Final checks: checkerboard (window + 0x2C), 20-row stripes without window, 0x2C2C + CS toggle, full 0xFFFF fill with both RS/CS
  assignments: all **no change**. Only commands have visible effects (on/off, inversion, reset, sleep, normal mode).
  A light/dark band at one end of the screen follows inversion, so something was written once (probably in the first search round), but it can't be reproduced.
- The user suspects the panel may be faulty. TFT work is parked; next step is CAN with a working display.
- 2026-12-14 test firmware (iondisp-dpc18/tools/testfw) flashed to sector 0 and running. Buttons are active low with external pull-ups:
  L1 = PC2 (bounces ~50 ms, so needs debouncing), L2 = PC3, L3 = PC4. R1 changes no digital input on PA/PB/PC/PD/PH (CAN and SWD excluded) and no analog level on PA1-6, PB0-1, PC0-1, PC5 while the bench supply powers the board: probably wired only to the power-on circuit (regulator enable).
  The board needs the bench supply on its main input: on ST-Link power alone VDD sits at ~2.0 V and flash erase browns out.
- 2026-12-14 final display check on a measured 3.31 V supply: reset + sleep out + 0x3A 55 + MADCTL 00 + inversion + display on + full window + checkerboard,
  with RS=PC6/CS=PC8 and with RS=PC8/CS=PC6: noise both times. The panel is written off as faulty (it accepts commands but never shows pixel data).
- Also tried the LCD8 (iondisp) style with an extra RS candidate group: PA4/PA5/PC14/PC15 low for commands, high for data, then init + checkerboard: uniform noise.
  Ruled out: RS on an undriven pin among those four.
- A second (new) panel behaves the same: start-up gives a white flash, then noise; the checkerboard never appears with either RS/CS assignment.
  Two panels failing identically means the cause is on the board/driver side, not the panel. Commands without parameters work, but no data
  write (parameter or pixel) has ever been seen to land. Next: trace RS/CS/WR/RD/RESET from the 44-pin FPC pads to the MCU, or capture the stock init.
- LCD8-type (known-good) panel: iondisp's ST7796S and ILI9488 inits, each with RS=PC6/CS=PC8 and RS=PC8/CS=PC6, + checkerboard: noise all four.
  MADCTL 0x00<->0x80 toggled each second (parameter write) with RS=PC6 and with RS=PC8: no visible change either way.
  So data writes (RS high) never reach the controller on this board with the current pin map. Suspects: the real RS line, the RD line, or a
  level/strobe detail. Needs the RS/CS/RD/RESET pads traced to the MCU, or a logic capture of a stock DPC18 at power-up.

## TFT SOLVED (2026-12-14, LCD8-type panel)
- **WR = PC6** (latch on the rising edge), **RS = PC8** (low = command, high = data). PA0 makes no difference (both levels work).
  The early search mistook PA0 for WR because every command also toggled PC6; every data write before this never strobed PC6.
- Proof: tools/probe/sweep3.c combos 1 and 3 (WR PC6, RS PC8; PA0 high / low) drew "01" and "03" in white on black. Combos 2/4 (swapped) did nothing.
- The init used: 0x01, 0x11, 0x3A 0x55, 0x36 0x48, 0x20, 0x13, 0x29, window 320x480, 0x2C, 16-bit pixels on PB0-15.
- This panel shows white when the display is off.
- Colour/orientation confirmed (LCD8-type panel): MADCTL 0x48 + inversion off (0x20) gives correct colours (0xF800 red, 0x07E0 green,
  0x001F blue) and memory origin top-left, portrait 320x480 as mounted. RGB565 on PB0-15 in a single 16-bit write per pixel.
- 2026-12-14: iondisp's LCD driver is ported (src/lcd.c, src/board.h). The test firmware draws a live status page (title, serial,
  L1/L2/L3 highlight, press count, CAN counters) on the LCD8-type panel. Confirmed working on hardware.
