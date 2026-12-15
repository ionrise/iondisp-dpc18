# IONRISE over CAN (DPC18)

The DPC18 has CAN only, so the IONRISE protocol (protocol/IONRISE_PROTOCOL.md, written for a UART) travels over the
display's CAN bus. The transport is deliberately thin:

- **Bus:** 250 kbit/s, 29-bit IDs in the Bafang layout `src[28:24] dst[23:19] op[18:16] cmd[15:0]`.
- **Frames:** op 7 (Bafang uses 0-6) and cmd `0x4952` ("IR").

| direction | CAN ID |
|-----------|--------|
| display (3) → controller (2) | `0x03174952` |
| controller (2) → display (3) | `0x021F4952` |

- **Payload:** the IONRISE UART byte stream unchanged (0xA5 sync, length, payload, CRC-16), cut into frames of
  1-8 bytes and sent in order. CAN keeps one sender's frames in order and checks each frame, so the receiver feeds
  the bytes into the same parser it uses on a UART. A frame never carries bytes of two IONRISE frames; a new IONRISE
  frame starts in a new CAN frame.
- **Display ID** in HELLO: `0x02` (`ION_DISPLAY_IONDISP_DPC18`). The proof is computed with it as with `0x01`.

Display side: `src/ionlink_port.c`. The controller side (EBiCS) needs the same few lines around its IONRISE parser
plus a CAN transceiver on the controller (the Lishui F103 has bxCAN on PA11/PA12). Not done yet.

The display's own registers on the same bus (`src/candisp.c`): 6000-6004 identity strings (long responses), and
`B000` with "IONBOOT!" reboots it into the CAN bootloader (src/bootshare.h).
