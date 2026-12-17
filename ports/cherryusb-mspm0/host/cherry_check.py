#!/usr/bin/env python3
"""Check the CherryUSB CDC ACM + HID composite image on the LP-MSPM0G5187 from the Mac.

  cherry_check.py --flash IMAGE --probe <probe serial>   write the image through DSLite, then test
  cherry_check.py --reset --probe <probe serial>         pulse the reset line (xds110reset), then test
  cherry_check.py                                        test what is plugged in
  cherry_check.py --selftest                             checks this script's logic against a pseudo-terminal echo, no board

Steps
  1. Optional start: flash or reset line. Records the time until the device (vendor id 0xCAFE, product id 0x4CB1)
     is listed in the USB registry and its serial port exists, polled every 10 ms. After a reset line the script first
     waits for the old entry to leave, so a stale entry is not counted.
  2. CDC: opens only the port whose name carries the device's USB serial string. Sends BLOCKS blocks of KB kB of seeded
     random bytes while a thread collects the echo, compares length and CRC-32 of each block, prints kB/s each way.
  3. HID: opens the device by vendor id, product id and serial string through libhidapi and reads N input reports.
     Each must be 8 bytes, carry the magic bytes C4 B1, pass both check fields and have a sequence number one
     above the previous report's (mod 65536).
Exit code 0 only when every block and every report passes.
"""
import argparse, binascii, ctypes, ctypes.util, glob, os, random, re, select, subprocess, sys, termios, threading, time, tty, zlib

VID, PID = 0xCAFE, 0x4CB1
DSLITE = "/Applications/ti/uniflash_9.6.0/dslite.sh"
XDS110RESET = "/Applications/ti/uniflash_9.6.0/simplelink/imagecreator/bin/xds110reset"


def usb_devices():
    out = subprocess.run(["ioreg", "-p", "IOUSB", "-l", "-w0"], capture_output=True, text=True).stdout
    devs, cur = [], None
    for line in out.splitlines():
        if "+-o " in line:
            cur = {}
            devs.append(cur)
        if cur is None:
            continue
        m = re.search(r'"(idVendor|idProduct)" = (\d+)', line)
        if m:
            cur[m.group(1)] = int(m.group(2))
        m = re.search(r'"(USB Product Name|USB Serial Number)" = "([^"]*)"', line)
        if m:
            cur[m.group(1)] = m.group(2)
    return devs


def find_board():
    for d in usb_devices():
        if d.get("idVendor") == VID and d.get("idProduct") == PID:
            return d.get("USB Serial Number", "")
    return None


def port_for(serial):
    hits = sorted(glob.glob("/dev/cu.usbmodem%s*" % serial))
    return hits[0] if hits else None


def wait_for_board(limit_s):
    t0 = time.monotonic()
    while time.monotonic() - t0 < limit_s:
        s = find_board()
        if s is not None:
            p = port_for(s)
            if p:
                return s, p, time.monotonic() - t0
        time.sleep(0.01)
    return None, None, None


def wait_gone(limit_s):
    t0 = time.monotonic()
    while time.monotonic() - t0 < limit_s:
        if find_board() is None:
            return True
        time.sleep(0.01)
    return False


def open_raw(path):
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    tty.setraw(fd)
    attrs = termios.tcgetattr(fd)
    attrs[2] |= termios.CLOCAL | termios.CREAD
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    return fd


def echo_run(fd, data, timeout_s=30.0):
    got = bytearray()
    done = threading.Event()

    def reader():
        while len(got) < len(data) and not done.is_set():
            r, _, _ = select.select([fd], [], [], 0.2)
            if r:
                chunk = os.read(fd, 65536)
                if chunk:
                    got.extend(chunk)

    th = threading.Thread(target=reader, daemon=True)
    t0 = time.monotonic()
    th.start()
    view, pos = memoryview(data), 0
    while pos < len(view) and time.monotonic() - t0 < timeout_s:
        _, w, _ = select.select([], [fd], [], 0.2)
        if w:
            try:
                pos += os.write(fd, view[pos:pos + 4096])
            except BlockingIOError:
                pass
    th.join(max(0.0, timeout_s - (time.monotonic() - t0)))
    t1 = time.monotonic()
    done.set()
    return bytes(got), t1 - t0


def cdc_check(fd, kb, blocks, seed):
    ok, rates, matched = True, [], 0
    for i in range(blocks):
        rnd = random.Random(seed * 100 + i)
        data = bytes(rnd.getrandbits(8) for _ in range(kb * 1024))
        back, secs = echo_run(fd, data)
        same = len(back) == len(data) and zlib.crc32(back) == zlib.crc32(data)
        ok &= same
        matched += same
        rates.append(kb / secs)
        print("  cdc block %d: sent %d B, got %d B, crc32 %08x vs %08x %s, %.3f s, %.1f kB/s each way" % (
            i + 1, len(data), len(back), zlib.crc32(data), zlib.crc32(back), "match" if same else "MISMATCH", secs, kb / secs), flush=True)
    return ok, rates, matched


def load_hid():
    """libhidapi for this Python's architecture (a Homebrew copy of the other architecture fails to load and is skipped)."""
    cands = ["/opt/homebrew/lib/libhidapi.dylib", "/usr/local/lib/libhidapi.dylib"]
    for name in ("hidapi", "hidapi-libusb"):
        path = ctypes.util.find_library(name)
        if path:
            cands.append(path)
    for p in cands:
        if os.path.exists(p):
            try:
                return ctypes.CDLL(p)
            except OSError:
                continue
    return None


def hid_check(serial, n, lib=None):
    """Read n reports; returns (ok, passed, intervals_ms list)."""
    lib = lib or load_hid()
    if lib is None:
        print("  hid: libhidapi not found")
        return False, 0, []
    lib.hid_open.restype = ctypes.c_void_p
    lib.hid_open.argtypes = [ctypes.c_ushort, ctypes.c_ushort, ctypes.c_wchar_p]
    lib.hid_read_timeout.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_int]
    lib.hid_close.argtypes = [ctypes.c_void_p]
    dev = lib.hid_open(VID, PID, serial)
    if not dev:
        print("  hid: hid_open failed for %04x:%04x serial %s" % (VID, PID, serial))
        return False, 0, []
    buf = ctypes.create_string_buffer(64)
    prev, good, bad, stamps = None, 0, 0, []
    t_end = time.monotonic() + 30
    try:
        while good + bad < n and time.monotonic() < t_end:
            r = lib.hid_read_timeout(dev, buf, 64, 500)
            if r <= 0:
                bad += 1
                print("  hid: read returned %d" % r)
                continue
            now = time.monotonic()
            b = buf.raw[:r]
            seq = b[0] | b[1] << 8
            x = 0
            for c in b[:7]:
                x ^= c
            valid = (r == 8 and b[2] == 0xC4 and b[3] == 0xB1 and b[4] == (seq & 0xFF) ^ 0x5A
                     and b[5] == (b[4] + 1) & 0xFF and b[6] == (b[4] + 2) & 0xFF and b[7] == x)
            seq_ok = prev is None or seq == (prev + 1) & 0xFFFF
            if valid and seq_ok:
                good += 1
            else:
                bad += 1
                print("  hid: bad report %s (prev seq %s)" % (binascii.hexlify(b).decode(), prev))
            prev = seq
            stamps.append(now)
    finally:
        lib.hid_close(dev)
    iv = [(b - a) * 1000 for a, b in zip(stamps, stamps[1:])]
    return bad == 0 and good == n, good, iv


def start(a):
    if a.flash:
        r = subprocess.run([DSLITE, "--mode", "flash", "-c", a.ccxml, "-e", "-f", "-v", "-u", a.flash], capture_output=True, text=True)
        if "Success" not in r.stdout:
            sys.exit("flash failed:\n" + r.stdout[-400:])
        return "flash"
    if a.reset:
        subprocess.run([XDS110RESET, "-s", a.probe], capture_output=True, text=True, timeout=30)
        return "reset line"
    return None


def selftest(kb, blocks):
    master, slave = os.openpty()
    tty.setraw(slave)
    stop = threading.Event()

    def echo():
        while not stop.is_set():
            r, _, _ = select.select([slave], [], [], 0.1)
            if r:
                os.write(slave, os.read(slave, 4096))

    threading.Thread(target=echo, daemon=True).start()
    tty.setraw(master)
    ok, rates, _ = cdc_check(master, kb, blocks, 7)
    stop.set()
    print("selftest (pseudo-terminal echo, not the board): cdc", "PASS" if ok else "FAIL")
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kb", type=int, default=64)
    ap.add_argument("--blocks", type=int, default=5)
    ap.add_argument("--reports", type=int, default=200)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--flash")
    ap.add_argument("--reset", action="store_true")
    ap.add_argument("--probe")
    ap.add_argument("--ccxml")
    ap.add_argument("--wait", type=float, default=20.0)
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        sys.exit(0 if selftest(a.kb, a.blocks) else 1)
    if (a.flash or a.reset) and not a.probe:
        sys.exit("--flash and --reset need --probe")
    repo = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
    a.ccxml = a.ccxml or os.path.join(repo, "mspm0g5187", "MSPM0G5187_%s.ccxml" % (a.probe or ""))
    how = start(a)
    t_start = time.monotonic()
    if how == "reset line":
        gone = wait_gone(2.0)
        print("reset line: old device entry %s" % ("left the registry" if gone else "did not leave within 2 s"))
    serial, port, enum_s = wait_for_board(a.wait)
    if not port:
        print("NO DEVICE: no USB device %04x:%04x with a serial port appeared within %.0f s" % (VID, PID, a.wait))
        sys.exit(2)
    if how:
        print("enumeration: %04x:%04x serial %s port %s listed %.3f s after the %s command returned" % (VID, PID, serial, port, enum_s if how == "flash" else time.monotonic() - t_start, how))
    else:
        print("device %04x:%04x serial %s port %s" % (VID, PID, serial, port))
    time.sleep(0.3)
    fd = open_raw(port)
    try:
        print("CDC: %d blocks of %d kB" % (a.blocks, a.kb))
        cok, rates, matched = cdc_check(fd, a.kb, a.blocks, a.seed)
    finally:
        os.close(fd)
    rates.sort()
    print("CDC: %d of %d blocks match; median %.1f kB/s each way (min %.1f, max %.1f)" % (
        matched, a.blocks, rates[len(rates) // 2], rates[0], rates[-1]))
    print("HID: reading %d reports" % a.reports)
    hok, good, iv = hid_check(serial, a.reports)
    if iv:
        print("HID: %d of %d reports valid with consecutive sequence numbers; interval mean %.2f ms, min %.2f, max %.2f" % (
            good, a.reports, sum(iv) / len(iv), min(iv), max(iv)))
    ok = cok and hok
    print("RESULT:", "PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
