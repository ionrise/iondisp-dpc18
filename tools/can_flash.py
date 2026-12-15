"""Update the iondisp DPC18 application over CAN with the BESST cable (protocol in src/bootshare.h).

    python tools/can_flash.py build/dpc18.bin          flash the application
    python tools/can_flash.py --info                   only ask the bootloader what it has

Close BESST first: only one program can use the cable. The running application is asked to reboot into the
bootloader; if it doesn't answer (no or broken application), switch the display off and on while this waits:
the bootloader stays when it hears BL_INFO right after a reset.
"""
import os, queue, struct, sys, threading, time, zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from besst_can import Cable, decode  # noqa: E402

PC, DISP = 5, 3
ENTER, INFO, VER, ERASE, BLOCK, COMMIT, CHECK, RUN, DATA = 0xB000, 0xB001, 0xB002, 0xB003, 0xB004, 0xB005, 0xB006, 0xB007, 0xB100
BLOCK_SIZE, APP_MAX = 256, 192 * 1024
STATUS = {0: "ok", 1: "bad command", 2: "bad argument", 3: "flash error", 4: "verify error", 5: "frames missing", 6: "crc error"}


def cid(op, cmd, src=PC, dst=DISP):
    return (src << 24) | (dst << 19) | (op << 16) | cmd


def crc16(b):
    c = 0xFFFF
    for x in b:
        c ^= x << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


class Link:
    def __init__(self):
        self.c = Cable()
        self.q = queue.Queue()
        threading.Thread(target=self._rx, daemon=True).start()
        self.c.write([0x34, 0, 0, 1, 1])                       # bus on
        time.sleep(0.2)

    def _rx(self):
        while True:
            try:
                f = decode(self.c.read())
            except OSError:
                return
            if f:
                self.q.put(f)

    def send(self, cmd, data=b""):
        self.c.send_frame(cid(0, cmd), data)

    def wait(self, cmd, timeout):
        end = time.time() + timeout
        while time.time() < end:
            try:
                i, d = self.q.get(timeout=max(0.01, end - time.time()))
            except queue.Empty:
                break
            if i == cid(2, cmd, DISP, PC):
                return d
        return None

    def call(self, cmd, data=b"", timeout=0.5, tries=3):
        for _ in range(tries):
            self.send(cmd, data)
            r = self.wait(cmd, timeout)
            if r is not None:
                return r
        return None

    def flush(self):
        while not self.q.empty():
            self.q.get_nowait()


def connect(link, wait_s=20):
    """Ask the application to reboot, then keep asking BL_INFO until the bootloader answers."""
    link.send(ENTER, b"IONBOOT!")
    time.sleep(0.3)
    end, told = time.time() + wait_s, False
    while time.time() < end:
        link.send(INFO)
        r = link.wait(INFO, 0.03)
        if r and len(r) >= 8 and r[0] == 0:
            # each BL_INFO makes the bootloader check the whole image (~50 ms): let the queued ones finish
            quiet = time.time()
            while time.time() - quiet < 0.3:
                try:
                    link.q.get(timeout=0.05)
                    quiet = time.time()
                except queue.Empty:
                    pass
            return r
        if not told and time.time() > end - wait_s + 2:
            print("no bootloader yet: switch the display off and on (or hold L1 + L3 while switching on)")
            told = True
            link.send(ENTER, b"IONBOOT!")
    sys.exit("the bootloader did not answer")


def version(link):
    s = b""
    for off in range(0, 24, 7):
        r = link.call(VER, bytes([off]))
        if not r:
            break
        s += r[1:]
    return s.split(b"\0")[0].decode(errors="replace")


def main():
    args = sys.argv[1:]
    if not args:
        sys.exit(__doc__)
    link = Link()
    r = connect(link)
    print(f"bootloader {r[1]}, application {'valid' if r[2] else 'missing'}"
          + (f" ({version(link)})" if r[2] else "") + f", room {struct.unpack_from('<I', r, 4)[0] // 1024} KB")
    if args[0] == "--info":
        return

    img = open(args[0], "rb").read()
    if len(img) > APP_MAX or struct.unpack_from("<I", img, 0x200)[0] != 0x50504149:
        sys.exit(f"{args[0]}: not an iondisp DPC18 application image")
    if len(img) % BLOCK_SIZE:
        img += b"\xff" * (BLOCK_SIZE - len(img) % BLOCK_SIZE)

    t0 = time.time()
    print(f"erasing for {len(img)} bytes ...")
    r = link.call(ERASE, struct.pack("<I", len(img)), timeout=8, tries=1)
    if not r or r[0]:
        sys.exit(f"erase failed: {STATUS.get(r[0], r[0]) if r else 'no answer'}")

    n = len(img) // BLOCK_SIZE
    for b in range(n):
        off = b * BLOCK_SIZE
        blk = img[off:off + BLOCK_SIZE]
        for attempt in range(6):
            link.flush()
            r = link.call(BLOCK, struct.pack("<I", off))
            if not r or r[0]:
                continue
            for i in range(BLOCK_SIZE // 8):
                link.c.send_frame(cid(0, DATA + i), blk[8 * i:8 * i + 8])
            r = link.call(COMMIT, struct.pack("<H", crc16(blk)), timeout=0.5, tries=1)
            if r and r[0] == 0:
                break
            why = STATUS.get(r[0], r[0]) if r else "no answer"
            if r and r[0] in (3, 4):
                sys.exit(f"block 0x{off:05X}: {why}")
            print(f"\nblock 0x{off:05X}: {why}, again")
        else:
            sys.exit(f"block 0x{off:05X} failed 6 times")
        if b % 8 == 7 or b == n - 1:
            print(f"\r{100 * (b + 1) // n:3d} %  {off + BLOCK_SIZE:6d} / {len(img)} bytes", end="", flush=True)
    print(f"\nwritten in {time.time() - t0:.1f} s")

    r = link.call(CHECK, timeout=2)
    want = zlib.crc32(img[:len(open(args[0], 'rb').read()) - 4]) & 0xFFFFFFFF
    if not r or not r[1]:
        sys.exit("check failed: the bootloader doesn't accept the image")
    print(f"check ok, crc {struct.unpack_from('<I', r, 4)[0]:08X} (file {want:08X})")
    link.call(RUN)
    print("started")


if __name__ == "__main__":
    main()
