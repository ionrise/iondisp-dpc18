"""Decode a USBPcap capture of the Bafang BESST cable (USB HID 0323:0627) into Bafang CAN frames.

Usage: python besst_decode.py capture.pcap [--all]
Needs tshark (Wireshark) on PATH or at the default install path. --all keeps the periodic broadcasts.

HID report layout (64 bytes), as seen in captures:
  [0]    report type: 0x12 = frame received from the bus, 0x15 = frame for the cable to send,
         0x30/0x31/0x32 = cable info (firmware / ? / hardware strings), 0x34 = bus on/off
  [1..2] 0
  [3..6] 29-bit CAN ID, little-endian
  [7]    DLC
  [8..]  data
Bafang CAN ID: bits 28..24 source, 23..19 destination, 18..16 operation, 15..0 command (register).
"""
import subprocess, sys, os

TSHARK = os.environ.get("TSHARK", r"C:\Program Files\Wireshark\tshark.exe")
NODES = {1: "sensor", 2: "controller", 3: "display", 4: "battery", 5: "besst"}
OPS = {0: "write", 1: "read", 2: "resp", 3: "op3", 4: "long-start", 5: "long-cont", 6: "long-end", 7: "op7"}
PERIODIC = {0x6300, 0x6303}


def reports(path):
    out = subprocess.run([TSHARK, "-r", path, "-T", "fields", "-e", "frame.time_relative",
                          "-e", "usb.endpoint_address", "-e", "usb.data_len", "-e", "usb.capdata", "-e", "usbhid.data"],
                         capture_output=True, text=True, check=True).stdout
    for line in out.splitlines():
        f = line.split("\t")
        if len(f) < 5 or not f[2] or int(f[2]) == 0:
            continue
        data = bytes.fromhex((f[3] or f[4]).replace(":", ""))
        if data:
            yield float(f[0]), f[1], data


def main():
    path = sys.argv[1]
    keep_all = "--all" in sys.argv
    longbuf = {}
    for t, ep, r in reports(path):
        kind = r[0]
        if kind in (0x12, 0x15):
            cid = int.from_bytes(r[3:7], "little")
            dlc = r[7]
            data = r[8:8 + dlc]
            src, dst, op, cmd = cid >> 24, (cid >> 19) & 0x1F, (cid >> 16) & 7, cid & 0xFFFF
            if cmd in PERIODIC and not keep_all:
                continue
            note = ""
            if op == 4:
                longbuf[src] = bytearray(); note = f"  total {data[0] if data else '?'} bytes"
            elif op in (5, 6):
                longbuf.setdefault(src, bytearray()).extend(data)
                if op == 6:
                    note = f"  => {bytes(longbuf[src]).decode('ascii', 'replace')!r}"
            elif data and all(32 <= b < 127 for b in data):
                note = f"  {data.decode()!r}"
            print(f"{t:9.3f} {'TX' if kind == 0x15 else 'RX'} {cid:08X} "
                  f"{NODES.get(src, src)}->{NODES.get(dst, dst)} {OPS[op]:<10} {cmd:04X} [{dlc}] {data.hex(' ')}{note}")
        else:
            txt = r[4:4 + r[3]] if len(r) > 4 else b""
            print(f"{t:9.3f} {'PC>' if ep == '0x01' else '<CB'} cable {kind:02X} {r[:8].hex(' ')}  {txt.decode('ascii', 'replace')!r}")


if __name__ == "__main__":
    main()
