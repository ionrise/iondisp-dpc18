"""mkbafang.py - wrap a raw image for the second DPC18 board (i.MX RT, Bafang updater) in Bafang's file format.

Header (32 bytes), as in Bafang's own DPC18 file DPC18CP13011.0 HW1.4:
  0-4   03 50 83 00 40   product code 03 50, 0x80 | node 3 (display), new format
  12-15 00 00 64 80      copied unchanged from Bafang's file (its meaning isn't known; it is not the plain length)
  16-17 CRC-16/XMODEM of the payload, big-endian (BESST checks it)
The payload is the image linked at 0x60080000, padded with 0xFF to exactly the size of Bafang's own payload
(0x36480), so that everything but the CRC matches a file the updater is known to take.

usage: python tools/mkbafang.py image.raw out.bin
"""
import sys

PAYLOAD = 0x36480
HEADER = bytes.fromhex('0350830040000000000000000000648000000000000000000000000000000000')

def crc16_xmodem(data):
    r = 0
    for v in data:
        r ^= v << 8
        for _ in range(8):
            r = ((r << 1) ^ 0x1021) & 0xFFFF if r & 0x8000 else (r << 1) & 0xFFFF
    return r

def main():
    img = open(sys.argv[1], 'rb').read()
    if len(img) > PAYLOAD:
        sys.exit('image is %d bytes, more than the %d of Bafang\'s own' % (len(img), PAYLOAD))
    sp, rst = int.from_bytes(img[0:4], 'little'), int.from_bytes(img[4:8], 'little')
    if not (0x20000000 <= sp <= 0x20020000 and 0x60080000 <= rst < 0x60080000 + PAYLOAD):
        sys.exit('vector table looks wrong: SP %08X reset %08X' % (sp, rst))
    pay = img + b'\xff' * (PAYLOAD - len(img))
    h = bytearray(HEADER)
    c = crc16_xmodem(pay)
    h[16], h[17] = c >> 8, c & 0xFF
    open(sys.argv[2], 'wb').write(bytes(h) + pay)
    print('%s: %d bytes of code (%d %% of the slot), SP %08X, reset %08X, CRC %04X'
          % (sys.argv[2], len(img), len(img) * 100 // PAYLOAD, sp, rst, c))

if __name__ == '__main__':
    main()
