#!/usr/bin/env python3
"""Check the TinyUSB CDC echo image on the LP-MSPM0G5187 from the Mac.

  cdc_check.py [--kb 256] [--runs 3] [--flash IMAGE --probe <probe serial>]
  cdc_check.py --selftest          checks this script's own logic against a pseudo-terminal echo, no board

What it does
  1. Finds the board's USB device by vendor id 0xCAFE and product string "TinyUSB Device" in the USB registry,
     reads its USB serial string and finds the matching /dev/cu.usbmodem<serial>* port. It never opens another port.
  2. With --flash it first writes IMAGE through DSLite (probe chosen by serial) and times how long the device takes to
     show up in the registry after the flash command returns (enumeration time, polled every 25 ms).
  3. Sends N kB of pseudo-random bytes (seeded, so a run can be repeated) while a reader thread collects the echo,
     compares the length and SHA-256 of what came back, and prints the throughput.
Exit code 0 only when every run returns every byte with the same checksum.
"""
import argparse, glob, hashlib, os, random, re, subprocess, sys, threading, time, tty, termios, select

VID = 0xCAFE
PRODUCT = "TinyUSB Device"


def usb_devices():
    """Registry entries as dicts with idVendor, product and serial (empty when absent)."""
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
        if d.get("idVendor") == VID and d.get("USB Product Name") == PRODUCT:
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
        time.sleep(0.025)
    return None, None, None


def echo_run(fd, data, timeout_s=60.0):
    """Write data while reading; returns (bytes_back, seconds)."""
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
    done.set()
    return bytes(got), time.monotonic() - t0


def open_raw(path):
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    tty.setraw(fd)
    attrs = termios.tcgetattr(fd)
    attrs[2] |= termios.CLOCAL | termios.CREAD
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    return fd


def run_checks(fd, kb, runs):
    ok = True
    for i in range(1, runs + 1):
        rnd = random.Random(1000 + i)
        data = bytes(rnd.getrandbits(8) for _ in range(kb * 1024))
        back, secs = echo_run(fd, data)
        same = hashlib.sha256(back).hexdigest() == hashlib.sha256(data).hexdigest() and len(back) == len(data)
        ok &= same
        # echo moves every byte twice (out and back), so the line carried 2 x kb in `secs`
        print("run %d: sent %d B, got %d B, sha256 %s, %.2f s, %.1f kB/s each way (%.1f kB/s both)" % (
            i, len(data), len(back), "match" if same else "MISMATCH", secs,
            kb / secs, 2 * kb / secs), flush=True)
    return ok


def selftest(kb, runs):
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
    ok = run_checks(master, kb, runs)
    stop.set()
    print("selftest (pseudo-terminal echo, not the board):", "PASS" if ok else "FAIL")
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kb", type=int, default=256)
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--flash", help="image to write first (needs --probe); times the enumeration")
    ap.add_argument("--probe", help="XDS110 serial, for --flash")
    ap.add_argument("--ccxml", help="ccxml for --flash (default: mspm0g5187/MSPM0G5187_<probe>.ccxml in the repo)")
    ap.add_argument("--wait", type=float, default=20.0, help="seconds to wait for the device")
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        sys.exit(0 if selftest(a.kb, a.runs) else 1)

    if a.flash:
        if not a.probe:
            sys.exit("--flash needs --probe")
        repo = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
        ccxml = a.ccxml or os.path.join(repo, "mspm0g5187", "MSPM0G5187_%s.ccxml" % a.probe)
        dslite = "/Applications/ti/uniflash_9.6.0/dslite.sh"
        r = subprocess.run([dslite, "--mode", "flash", "-c", ccxml, "-e", "-f", "-v", "-u", a.flash],
                           capture_output=True, text=True)
        if "Success" not in r.stdout:
            sys.exit("flash failed:\n" + r.stdout[-400:])
        serial, port, enum_s = wait_for_board(a.wait)
        if port:
            print("enumeration: device with serial %s and port %s appeared %.3f s after the flash command returned"
                  % (serial, port, enum_s))
    else:
        serial, port, enum_s = wait_for_board(a.wait)
    if not port:
        print("NO DEVICE: no USB device with vendor id 0xCAFE and product \"%s\" appeared within %.0f s" % (PRODUCT, a.wait))
        sys.exit(2)
    print("USB serial string %s, port %s" % (serial, port))
    fd = open_raw(port)
    try:
        ok = run_checks(fd, a.kb, a.runs)
    finally:
        os.close(fd)
    print("RESULT:", "PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
