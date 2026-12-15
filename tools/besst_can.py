"""Talk Bafang CAN through the BESST cable (USB HID 0323:0627) on Windows, without extra packages.

Usage:
  python besst_can.py read <node> <cmd>      e.g.  read 3 6008   (read register 0x6008 of the display)
  python besst_can.py listen [seconds]

Only reads and listening: it never writes registers or sends update commands.
Report layout (64 bytes, no report ID): see docs/BAFANG_CAN.md.
  0x34 01 01 = bus on; 0x15 = frame to send; 0x12 = frame received.
  Frame: [3..6] CAN ID little-endian, [7] DLC, [8..] data.
"""
import ctypes, ctypes.wintypes as wt, sys, time

VID, PID = 0x0323, 0x0627
NODES = {1: "sensor", 2: "controller", 3: "display", 4: "battery", 5: "besst"}

setupapi = ctypes.WinDLL("setupapi", use_last_error=True)
hid = ctypes.WinDLL("hid")
k32 = ctypes.WinDLL("kernel32", use_last_error=True)


class GUID(ctypes.Structure):
    _fields_ = [("Data1", wt.DWORD), ("Data2", wt.WORD), ("Data3", wt.WORD), ("Data4", ctypes.c_ubyte * 8)]


class SP_DEVICE_INTERFACE_DATA(ctypes.Structure):
    _fields_ = [("cbSize", wt.DWORD), ("InterfaceClassGuid", GUID), ("Flags", wt.DWORD), ("Reserved", ctypes.c_void_p)]


class HIDP_CAPS(ctypes.Structure):
    _fields_ = [("Usage", wt.USHORT), ("UsagePage", wt.USHORT), ("InputReportByteLength", wt.USHORT),
                ("OutputReportByteLength", wt.USHORT), ("FeatureReportByteLength", wt.USHORT),
                ("Reserved", wt.USHORT * 17), ("rest", wt.USHORT * 10)]


setupapi.SetupDiGetClassDevsW.restype = ctypes.c_void_p
setupapi.SetupDiGetClassDevsW.argtypes = [ctypes.POINTER(GUID), wt.LPCWSTR, wt.HWND, wt.DWORD]
setupapi.SetupDiEnumDeviceInterfaces.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.POINTER(GUID), wt.DWORD,
                                                 ctypes.POINTER(SP_DEVICE_INTERFACE_DATA)]
setupapi.SetupDiGetDeviceInterfaceDetailW.argtypes = [ctypes.c_void_p, ctypes.POINTER(SP_DEVICE_INTERFACE_DATA),
                                                      ctypes.c_void_p, wt.DWORD, ctypes.POINTER(wt.DWORD), ctypes.c_void_p]
k32.CreateFileW.restype = wt.HANDLE
k32.CreateFileW.argtypes = [wt.LPCWSTR, wt.DWORD, wt.DWORD, ctypes.c_void_p, wt.DWORD, wt.DWORD, wt.HANDLE]
k32.ReadFile.argtypes = [wt.HANDLE, ctypes.c_void_p, wt.DWORD, ctypes.POINTER(wt.DWORD), ctypes.c_void_p]
k32.WriteFile.argtypes = [wt.HANDLE, ctypes.c_void_p, wt.DWORD, ctypes.POINTER(wt.DWORD), ctypes.c_void_p]


def find_path():
    g = GUID()
    hid.HidD_GetHidGuid(ctypes.byref(g))
    h = setupapi.SetupDiGetClassDevsW(ctypes.byref(g), None, None, 0x12)  # PRESENT | DEVICEINTERFACE
    i = 0
    while True:
        d = SP_DEVICE_INTERFACE_DATA(); d.cbSize = ctypes.sizeof(d)
        if not setupapi.SetupDiEnumDeviceInterfaces(h, None, ctypes.byref(g), i, ctypes.byref(d)):
            return None
        need = wt.DWORD()
        setupapi.SetupDiGetDeviceInterfaceDetailW(h, ctypes.byref(d), None, 0, ctypes.byref(need), None)
        buf = ctypes.create_string_buffer(need.value)
        ctypes.cast(buf, ctypes.POINTER(wt.DWORD))[0] = 8 if ctypes.sizeof(ctypes.c_void_p) == 8 else 6
        setupapi.SetupDiGetDeviceInterfaceDetailW(h, ctypes.byref(d), buf, need, None, None)
        path = ctypes.wstring_at(ctypes.addressof(buf) + 4)
        if f"vid_{VID:04x}&pid_{PID:04x}" in path.lower():
            return path
        i += 1


class Cable:
    def __init__(self):
        path = find_path()
        if not path:
            sys.exit("BESST cable (USB 0323:0627) not found")
        self.h = k32.CreateFileW(path, 0xC0000000, 3, None, 3, 0, None)       # read handle
        self.hw = k32.CreateFileW(path, 0xC0000000, 3, None, 3, 0, None)      # write handle: a pending read must not delay writes
        if self.h in (None, wt.HANDLE(-1).value) or self.hw in (None, wt.HANDLE(-1).value):
            sys.exit(f"cannot open the cable (error {ctypes.get_last_error()}); close BESST first")
        pp = ctypes.c_void_p()
        hid.HidD_GetPreparsedData(self.h, ctypes.byref(pp))
        caps = HIDP_CAPS()
        hid.HidP_GetCaps(pp, ctypes.byref(caps))
        hid.HidD_FreePreparsedData(pp)
        self.out_len, self.in_len = caps.OutputReportByteLength, caps.InputReportByteLength

    def write(self, report):
        buf = bytes([0]) + bytes(report) + bytes(self.out_len - 1 - len(report))
        n = wt.DWORD()
        if not k32.WriteFile(self.hw, buf, len(buf), ctypes.byref(n), None):
            raise OSError(f"write failed ({ctypes.get_last_error()})")

    def read(self):
        buf = ctypes.create_string_buffer(self.in_len)
        n = wt.DWORD()
        if not k32.ReadFile(self.h, buf, self.in_len, ctypes.byref(n), None):
            raise OSError(f"read failed ({ctypes.get_last_error()})")
        return buf.raw[1:n.value]                      # drop report ID byte

    def send_frame(self, cid, data=b""):
        self.write(bytes([0x15, 0, 0]) + cid.to_bytes(4, "little") + bytes([len(data)]) + bytes(data))


def decode(r):
    if not r or r[0] != 0x12:
        return None
    cid = int.from_bytes(r[3:7], "little"); dlc = r[7]
    return cid, bytes(r[8:8 + dlc])


def fmt(cid, data):
    src, dst, op, cmd = cid >> 24, (cid >> 19) & 0x1F, (cid >> 16) & 7, cid & 0xFFFF
    return f"{cid:08X} {NODES.get(src, src)}->{NODES.get(dst, dst)} op{op} {cmd:04X} [{len(data)}] {data.hex(' ')}"


def main():
    import threading, queue
    c = Cable()
    q = queue.Queue()
    threading.Thread(target=lambda: [q.put(c.read()) for _ in iter(int, 1)], daemon=True).start()
    c.write([0x34, 0, 0, 1, 1])                          # bus on, as BESST does
    time.sleep(0.2)
    if sys.argv[1] == "listen":
        end = time.time() + float(sys.argv[2] if len(sys.argv) > 2 else 5)
        while time.time() < end:
            try: f = decode(q.get(timeout=0.2))
            except queue.Empty: continue
            if f: print(fmt(*f))
        return
    node, cmd = int(sys.argv[2]), int(sys.argv[3], 16)
    rid = (5 << 24) | (node << 19) | (1 << 16) | cmd      # BESST -> node, read
    ack = (5 << 24) | (node << 19) | (2 << 16) | cmd      # per-frame acknowledge in long replies
    print("TX", fmt(rid, b""))
    c.send_frame(rid)
    buf, end = bytearray(), time.time() + 2.0
    while time.time() < end:
        try: f = decode(q.get(timeout=0.2))
        except queue.Empty: continue
        if not f: continue
        cid, data = f
        src, dst, op = cid >> 24, (cid >> 19) & 0x1F, (cid >> 16) & 7
        if src != node or dst != 5: continue
        print("RX", fmt(cid, data))
        if op == 2: break                                       # plain reply
        if op in (5, 6): buf += data
        if op in (4, 5, 6): c.send_frame(ack)                   # acknowledge, as BESST does
        if op == 6: break
        end = time.time() + 1.0
    if buf: print("long reply:", buf.hex(" "), repr(bytes(buf)))


if __name__ == "__main__":
    main()
