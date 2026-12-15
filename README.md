# iondisp-dpc18: open firmware for the Bafang DPC18 (DP C18.C1, CAN version)

Sister project of [iondisp](../iondisp) (KT-LCD8H). Same goal: a display that speaks the ionrise protocol to the
EBiCS controller firmware, with bootloader + app, menus and ride screens.

> **Status (2026-12-15): bootloader + application.** The CAN bootloader (sector 0) runs on the first DPC18 and starts a
> test application. The iondisp application is ported to the STM32F205 and laid out for the portrait 320x480 screen
> and runs on the first DPC18 at 120 MHz (main screen, E30 with no controller). Updates go over CAN with the BESST cable
> (`tools/can_flash.py`: 96 KB in ~18 s, checked on the first DPC18). IONRISE runs over CAN ([docs/IONRISE_CAN.md](docs/IONRISE_CAN.md)); the
> EBiCS side and Bafang CAN controllers are still to do. Hardware notes: [docs/HW_NOTES.md](docs/HW_NOTES.md).

## Hardware

| Part | Details |
|---|---|
| MCU | **STM32F205RCT6** (LQFP64), Cortex-M3 r2p0, 256 KB flash (sectors 16/16/16/16/64/128 KB), 96 KB SRAM |
| TFT | 3.5" 320x480 IPS, 44-pin flex, 8080 parallel. Markings: FPC "PV0365B HX", "BSC035HVI1000-5700", "S-03500-10H" |
| Regulators | MP9486A (100 V buck, battery -> logic), MP2307DN (3 A buck, probably 5 V USB) |
| SWD | pads at the MCU's top-right corner (PA13/PA14), wired with black/brown/yellow |

## Pin map

| Function | Pin | Status |
|---|---|---|
| TFT D0-D15 | PB0-PB15 | confirmed: 16-bit RGB565 colours correct |
| TFT WR / RS | PC6 (latch on rising edge) / PC8 (low = command); PA0 not needed | confirmed: numbers and RGB bands drawn |
| TFT setup | MADCTL 0x48, inversion off (0x20), RGB565 on PB0-15, 320x480 portrait, origin top-left | confirmed |
| TFT RD | not found (no read-back ever seen) | open |
| Backlight | PA7 (TIM3_CH2 AF2 for PWM) | confirmed |
| Buttons (+, -, i, light, power) | PC0-PC4 (external pull-ups) | likely |
| CAN RX / TX | PA11 / PA12 | likely |
| Battery sense | PA4 (ratio 26.7) or PA5 (ratio 16.2) at 35.5 V | to confirm |
| PC5 | analog 0.37 V, external pull-down: transistor drive? | unknown |
| PA6, PC10 | external pull-ups | unknown |

## Build and install

```
make               build/dpc18.bin (application + CRC), build/dpc18_full.bin (bootloader + application)
make swd           first install over SWD (ST-Link): bootloader in sector 0, application in sectors 4-5
make can           update the application over CAN with the BESST cable (close BESST first)
make hello         build/hello.bin: smallest application, for testing the bootloader
make uisim         render every screen on the PC into build/ui_*.png (needs zig cc)
```

- **Flash map:** sector 0 bootloader (16 KB); sectors 1-2 settings, controller profile, error log and odometer (two
  copies, see src/settings.c); sector 3 spare; sectors 4-5 application (192 KB).
- **CAN update** (`python tools/can_flash.py build/dpc18.bin`): the running application is asked to reboot into the
  bootloader (B000 "IONBOOT!"); a broken application can be replaced by switching the display off and on while the
  tool waits, or by holding L1 + L3 while switching on. The bootloader checks every 256-byte block (CRC-16) and the
  whole image (CRC-32) before it starts it.
- **Keys:** L1 = UP, L2 = the middle key (iondisp's POWER role: click = next screen, hold = off), L3 = DOWN. R1 switches
  the power in hardware only.

## Layout (mirrors iondisp)

```
boot/        bootloader (sector 0, 16 KB): UART/CAN update, jumps to the app
src/         app: board, lcd (8080 on PB), system (120 MHz), buttons, vbat, can (bxCAN), bafang_can, ionlink_can,
             ui, menu, ride, settings, errlog, font, lang (ported from iondisp)
protocol/    ionrise protocol, vendored from iondisp (see VENDORED_FROM)
tools/       OpenOCD scripts for the STM32F2 (pin scan, ADC scan, probes); tools/probe = RAM probes
docs/        hardware notes
Makefile     arm-none-eabi-gcc, like iondisp
```


## Open questions
- **Controller link (decided 2026-12-14): CAN only**, two protocols on the same bus driver (bxCAN1, PA11/PA12):
  1. **Bafang CAN**, to stock Bafang CAN controllers (M-series / BBS CAN). Still to do: bitrate, IDs and frames.
  2. **ionrise over CAN**, to EBiCS. The ionrise protocol is defined for UART framing (0xA5 sync), so it needs a CAN
     transport (frame IDs, segmentation of longer messages) spelled out in protocol/IONRISE_PROTOCOL.md upstream in iondisp.
     The EBiCS side needs a CAN transceiver on the Lishui controller (the F103 has bxCAN on PA11/PA12).
  Open: pick the protocol automatically (listen for Bafang traffic vs. ionrise HELLO) or set it in a menu.
- **TFT:** memory writes don't show. Suspects: a data bit off PB0-7 order, an RGB-interface strap, or a controller init we haven't tried.
  A stock DPC18 flash dump would settle it.

The probe scripts in tools/probe still point at `C:/Users/honza/Documents/dpc18_backup/probe/*.bin`.

## Second DPC18 board (NXP i.MX RT106x)
Some DPC18s run on an NXP i.MX RT chip behind Bafang's own updater (Bafang file DPC18CP13011.0, HW 1.4).
`make rt` builds `build/rt/DPC18_iondisp_rt.bin`, which BESST loads like a Bafang display file. It runs on the
second display: screen, keys, CAN and the BESST hand-over work. See [docs/RT_PORT.md](docs/RT_PORT.md) for the pin map and the safety net: any fault, hang or
key combination hands the display back to Bafang's updater, so Bafang's file can always be loaded again.
