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
