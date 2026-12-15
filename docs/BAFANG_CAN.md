# Bafang CAN, as captured from BESST and a working DPC18

Source: capture 1, 2026-12-14. The working DPC18 was connected only to the BESST cable; no controller, battery or sensor was on the bus.
- The BESST cable's USB traffic was recorded with USBPcap and decoded with `tools/besst_decode.py`.
- Raw capture: `dpc18_backup/captures/besst_session1.pcap`. It is kept out of the repo because it holds the display's serial number.

## Bus and ID layout
29-bit extended IDs:

| bits  | field |
|-------|-------|
| 28–24 | source node |
| 23–19 | destination node |
| 18–16 | operation |
| 15–0  | command (register) |

Node addresses:
- 2 = controller and 3 = display: seen in this capture.
- 5 = BESST: seen in this capture.
- 1 = sensor and 4 = battery: assumed from the usual Bafang layout, not seen yet.

Operations seen:

| op | meaning |
|----|---------|
| 0 | write |
| 1 | read request (DLC 0) |
| 2 | normal response / write acknowledge; in a long transfer, BESST also uses it as a per-frame acknowledge |
| 4 | long response start; data = the total length in bytes |
| 5 | long response continuation |
| 6 | long response, last frame |

In op 5 and op 6 frames, the low 16 bits of the ID are the frame index (0, 1, 2, …), not the command.

The bit rate is not visible over USB. It is probably 250 kbit/s; confirm it with the on-board listener (`tools/probe/cansniff.c`).

## Display broadcasts (display → controller), sent with nothing else on the bus

| ID | period | DLC | data | guess |
|----|--------|-----|------|-------|
| 03106300 | 110 ms | 4 | 05 0B 01 01 | assist level / mode / light / status: to be mapped by pressing buttons during a capture |
| 03106303 | 1 s | 1 | 05 | ? |
| 03103000 | seen once (at shutdown?) | 4 | 00 00 00 50 | ? |

## Display registers BESST reads and writes (BESST → display)

| cmd | access | content seen |
|-----|--------|--------------|
| 6000 | read, long | hardware version `DP C18.C 1.4` |
| 6001 | read, long | software version `DPC18CP13011.0` |
| 6002 | read, long | model `DP C18.CAN` |
| 6003 | read, long | serial number (23 characters, `DPC18.C1.…`) |
| 6004 | read, long | 1 byte: 0x20 (customer number? blank) |
| 6301 | read | 8 bytes `7F 02 00 F6 18 00 4D 02`: odometer or trip data? Bytes 3–5 and 6302 bytes 2–4 both decode to 0x0018F6 = 6390 |
| 6302 | read | 5 bytes `94 00 F6 18 00` |
| 6202 | write (3 bytes), echoed in the op 2 ack | clock: hours, minutes, seconds in plain binary (not BCD). The user set the time zone to London (written 0A 22 0E = 10:34:14), then back (12 22 1A = 18:34:26). |

## BESST cable over USB (HID, VID 0323, PID 0627, 64-byte reports)

| report | direction | meaning |
|--------|-----------|---------|
| 0x30 | both | cable firmware string: `BESST.UC 3.0.3` |
| 0x31 | both | 1 byte (0x20) |
| 0x32 | both | cable hardware string: `BSF33.05` |
| 0x34 | both | bus on/off; 01 01 seen at connect and at disconnect |
| 0x12 | cable → PC | CAN frame received from the bus |
| 0x15 | PC → cable | CAN frame for the cable to send |

Frame reports (0x12 and 0x15) carry the CAN ID at bytes 3–6 (little-endian), the DLC at byte 7, then the data.

## Still to capture
- Button presses (assist up/down, light, walk) to map 03106300. Capture 2 (74 s of button presses, display on the BESST cable alone):
  the display ignored the buttons, and 03106300 stayed `05 0B 01 01` throughout. It probably locks its buttons while no controller answers, so this needs a controller on the bus.
- The display together with a Bafang controller: speed, battery and error frames.
- A firmware update from BESST: the transfer protocol, and possibly the stock image.

## Capture 3 (2026-12-14): a firmware update was attempted, but none ran
No .bin file was available locally, and BESST's online update failed, so no firmware crossed the bus. The capture still shows:
- **BESST's bus scan.** It reads 6001 three times, 0.5 s apart, from each node in turn: display (3), controller (2), node 9, sensor (1), battery (4), node 15. For nodes 4 and 15 it then also reads 4000. Only the display answered.
- **Display power-on.** The display reads battery registers 6400–6409, one every 50 ms, and gets no answer.
- **Display → controller 03103000** (4 bytes `00 00 00 xx`), sent at long intervals. The last byte rose over the session: 02, 10, 14, 26, 30, 37 (hex).
  It might be a counter or an error report; it is unknown.
- **Cable report 0x53** sent by BESST (meaning unknown).

## Update path, as used by the open DPC245 V3 firmware (github.com/glodnickim/evistdrive-hmi-dpc245v3, GPL-3.0)
Not yet verified on the DPC18. That project runs on a GD32F303 and installs through BESST's normal update, keeping the display's resident updater.
- **Flash layout (DPC245 V3):** updater at 0x08000000-0x08005FFF; app at 0x08006000-0x0803FFFD; app-valid marker `55 AA` at
  0x0803FFFE. The updater boots the app only when the marker is valid.
- **Installation file:** 32-byte header, then the app image written from the app base.
  - Bytes 0-11: `08 42 83 00 40 00 00 00 00 00 00 00`.
  - Bytes 12-15: payload length, big-endian.
  - Bytes 16-17: CRC16/XMODEM of the payload, big-endian.
  - Bytes 18-31: zero.
- **Update entry over CAN:** the updater sends `05194000 # 08 42 03 xx` (BESST to display, read 0x4000) every ~60 ms until
  the resident bootloader answers `032A4000`. The app reacts to that frame by clearing its own marker and resetting into the updater.
- **Identity strings:** BESST and the controller recognise the display by its 0x60xx strings. The open firmware keeps the
  stock ones; for the DPC18 these are 6000 `DP C18.C 1.4`, 6001 `DPC18CP13011.0`, 6002 `DP C18.CAN`.
- **Unknown for the DPC18**, so a file can't be built safely yet:
  - the app base and updater size (the F205 has 16 KB sectors; the first board's SRAM pointers hinted at an app at 0x08020000);
  - the marker address and value;
  - whether the header bytes `08 42 83 00 40` are the same for this model.
  A genuine DPC18 update file would answer all three.

## Register reads with tools/besst_can.py (2026-12-14, working DPC18, read-only)
- 6001 → `DPC18CP13011.0` (the script works).
- 6005 → 6 bytes `E9 F0 4F 87 B0 00`; 6006 → 6 bytes `F7 FE BF 38 48 00`. Meaning unknown (not the ASCII strings the DPC245 gives).
- 6007, 6008, 6009 → no reply. The DPC18 does not expose resident-bootloader info at 6008 the way the DPC245 does.
- The display broadcast 03106300 now reads `05 0B 00 01` (earlier `05 0B 01 01`): byte 2 may be the light state.

## How BESST 1.2.48 handles an update file (read from its app.asar, 2026-12-14)
BESST (PC) only checks the header and hands the file to the BESST box in 60-byte chunks; the box runs the CAN side.
- **New format:** header byte 2 is in 0x80..0x9E (`0x80 | target node`, so 0x83 = display) and byte 4 = 0x40.
  - The header is 32 bytes; bytes 16-17 must equal CRC16/XMODEM of file[32:], or BESST refuses ("Firmware crc check failed").
  - The box gets USB command 0x29 with length and CRC of file[16:], plus header bytes 0-4 (`08 42 83 00 40`).
  - The box then streams file[16:], so the 16 bytes at 16-31 go out ahead of the image.
- **Old format:** byte 2 in 1..14 (the plain node number). The header is 16 bytes, the box gets command 0x24 plus header bytes 0-2, and file[16:] is streamed.
- Byte 2 = 0x83 therefore just means "display, new format". It is not DPC245-specific.
- `08 42` is not explained; the box sends header bytes 0-2 as the CAN update request (`05194000 # 08 42 03`).
- BESST itself checks no model. Only the display's updater can accept or reject a file.

## App base clue from the first board's SRAM (stock firmware leftovers)
- Only 0x20000000-0x20002400 holds real data; the rest is power-on noise.
- The real code pointers are callbacks stored next to GPIOC, DMA2 and RTC addresses: 0x08010263-0x0801F59F.
  Constant data is at 0x080204xx.
- So the app starts at or below 0x08010000, which rules out 0x08020000.
  - Candidates: 0x08004000, 0x08008000, 0x0800C000, 0x08010000.
  - The most likely is 0x08004000: a 16 KB updater in sector 0, like the DPC245's 24 KB one.

## BESST update test files (tools/update, `sh tools/update/build.sh`; outputs in tools/update/out, not committed)
- `DPC18_iondisp_update_test_new.bin`: the DPC245 header byte for byte. Try this one first.
- `DPC18_iondisp_update_test_old.bin`: 16-byte old-format header `08 42 03 00` + zeros.
- Payload: 0x3C000 bytes for app base 0x08004000, 0xFF filled, `55 AA` at 0x0803FFFE.
  - The vector table points the reset at 0x08014001.
  - Four copies of the loader (stub.S) sit 16 KB apart, so start-up works for bases 0x08004000, 0x08008000, 0x0800C000 and 0x08010000.
  - The loader copies the RAM test app to 0x20000000 and reports the base it found.
- Once running, the screen shows "BESST UPDATE TEST 0.1" and APP BASE.
  - The app answers 6000-6002 with the stock DPC18 strings.
  - On `05194000 # 08 42 03 xx` it clears the marker and resets, so BESST can update again.

## BESST update attempts on the working DPC18 (2026-12-14), results
- New format (byte 2 = 0x83, the DPC245 header), 4 lengths:
  - The cable accepted each file with a matching CRC (`26 <crc> 01 01`) but never sent a progress report (0x28).
  - The display stayed on its updater's "erase" screen and was silent on CAN, even after a power cycle.
- Old format, byte 2 = 03: BESST names the target "battery 1". In the old format the codes are 01 controller (presumably), **02 display**, 03 battery 1.
- Old format, byte 2 = 02 (`08 42 02 00`):
  - The display left update mode and came back on the **stock firmware**, so nothing was ever erased.
  - On a retry, its broadcasts stop exactly when the cable gets the 0x24 command: the stock app hands over to the updater.
  - The cable takes the file (CRC OK), then BESST says "reconnect the component". A power cycle at that point gave no progress either.
- BESST's legacy serial path builds `AA 02 <byte1> <byte0> <byte2> 0D 0B` from the header. Its log text there says the
  first header bytes are the manufacturer code ("厂家代号"). So `08 42` is most likely a manufacturer/customer code,
  which the DPC18's updater checks against its own value. The DPC18's code is unknown; a genuine DPC18 update file would show it.

## The updater after the brute-force runs (2026-12-14, late)
- The CAN entry brute force (05194000 # b0 b1 02/03 00, groups of 256, no reply check) made the stock app hand over somewhere in
  `b0 = 00..03, d2 = 03`. The frames that followed probably reached the updater as commands.
  - **Since then the updater no longer starts the stock app.** The screen is dark or shows "erase", and a power cycle doesn't help.
  - **Lesson: never stream unchecked frames at a node that may have changed state.**
- The updater answers every 05194000 request with `032B4000 # 06 03 00 01` (op3, error), and a 6001 read with `032B6001 # 05 04 00 02`.
  - Once, right after it had been silent for 5 requests (it looked like a restart), it answered `03 B2 03 00` with `032A4000` (op2, OK).
    Then the screen showed "erase". Repeating `03 B2` gives the error again, so the OK seems tied to that moment, not to the code.
- BESST with the old-format dev02 file, from the "erase" state: the cable takes the file (CRC OK) but sends no progress, and the screen goes blank again.
- The cable drops off USB for ~2 s whenever the display is power-cycled, so it can't catch a short power-up window.

## Genuine Bafang update files (found locally) and BESST Pro (2026-12-14)
- **Controller file (Crussis CR X10NC…):**
  - Header `88 45 82 00` + 28 zero bytes, i.e. 32 bytes: product code, `0x80 | node`, then zeros. No length, CRC or 0x40.
  - Byte 32 starts the vector table (SP 0x20003000).
- **Battery/motor file (M400):** `53 45 01 00` + zeros, a 16-byte old header.
- **Display files in the controller layout:** `08 42 83` and `88 45 83`, payload from byte 32. The cable takes them (CRC OK), but the updater never starts the transfer.
- **BESST Pro 2.1.2** queries 6000/6001/6002/6003/6301/630B/630D/63A0 and gets `032B60xx # 05 04 00 02` (error) to every one while the updater runs.
  - So it can't identify the display and shows "Firmware not found". It can't take a serial typed in by hand.
- **Recovery without opening the case:** BESST Pro has a firmware application function (AddFirmWareApply/SendEmailByFirmwareApply). Request the genuine DPC18 file from Bafang with model, HW/SW and serial.

## Display <-> controller (stock Bafang M-series), as used by src/bafangctl.c
Not captured here: taken from the open DPC245 firmware (github.com/glodnickim/evistdrive-hmi-dpc245v3, `src/bafang_can.c`,
`src/dpc245_v3_profile.c`) and cross-checked with bafang_canable_pro (github.com/mdi-9/bafang_canable_pro). Little-endian.
Untested with a Bafang controller.

| ID | dir | content |
|----|-----|---------|
| 02F83200 | ctrl -> all | b0 battery %, b1-2 distance counter 10 m, b3 cadence rpm, b4-5 torque raw, b6-7 range 0.01 km |
| 02F83201 | ctrl -> all | b0-1 speed 0.01 km/h, b2-3 current 0.01 A (signed), b4-5 voltage 0.01 V, b6 ctrl temp +40, b7 motor temp +40 (0/FF none) |
| 02F83203 | ctrl -> all | b0-1 speed limit 0.01 km/h, b2-3 wheel code (inch<<4 \| tenths), b4-5 circumference mm |
| op 7, sub 0 | node 1/2/4 -> | error, b0 = code (decimal on Bafang displays) |
| 03106300 | disp -> ctrl, 100 ms | levels (3/5/9), assist code, light bit 0, 1 (trip active) |
| 03106303 | disp -> ctrl, 1 s | auto-off minutes, FF = never |

Assist codes: 3 levels 00 0C 02 03; 5 levels 00 0B 0D 15 17 03; 9 levels 00 01 0B 0C 0D 02 15 16 17 03; walk 06.
