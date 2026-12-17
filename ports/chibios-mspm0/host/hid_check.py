#!/usr/bin/env python3
"""Reads the keyboard-format reports of the ChibiOS HID image (vendor 0xCAFE, product 0x4CB3) through libhidapi and decodes the typed string.
  hid_check.py [--reset --probe <serial>] [--expect FOXRED-G5187-QMK-TEST] [--strings 3]
The usage page is vendor-defined so the Mac does not type into its own windows; the 8-byte report is a boot keyboard report. The script waits
for the device, reads input reports (timestamps kept), decodes key-down reports (modifier shift = 0x02) into characters, and passes when it
has seen the expected string --strings times in a row, each followed by the enter key (usage 40)."""
import argparse, ctypes, ctypes.util, os, re, subprocess, sys, time

VID, PID = 0xCAFE, 0x4CB3
XDS110RESET = "/Applications/ti/uniflash_9.6.0/simplelink/imagecreator/bin/xds110reset"

def load_hid():
    cands = ["/opt/homebrew/lib/libhidapi.dylib", "/usr/local/lib/libhidapi.dylib"]
    for name in ("hidapi", "hidapi-libusb"):
        p = ctypes.util.find_library(name)
        if p: cands.append(p)
    for p in cands:
        if os.path.exists(p):
            try: return ctypes.CDLL(p)
            except OSError: continue
    return None

def present():
    out = subprocess.run(["ioreg", "-p", "IOUSB", "-l", "-w0"], capture_output=True, text=True).stdout
    return ('"idVendor" = %d' % VID in out) and ('"idProduct" = %d' % PID in out)

def decode(mod, key):
    if 4 <= key <= 29: return chr(ord("A") + key - 4) if mod & 0x22 else chr(ord("a") + key - 4)
    if 30 <= key <= 38: return chr(ord("1") + key - 30)
    if key == 39: return "0"
    if key == 45: return "-"
    if key == 40: return "\n"
    return "?"

ap = argparse.ArgumentParser()
ap.add_argument("--reset", action="store_true"); ap.add_argument("--probe")
ap.add_argument("--expect", default="FOXRED-G5187-QMK-TEST"); ap.add_argument("--strings", type=int, default=3)
ap.add_argument("--wait", type=float, default=20.0)
a = ap.parse_args()
t_start = time.monotonic()
if a.reset:
    subprocess.run([XDS110RESET, "-s", a.probe], capture_output=True, text=True, timeout=30)
    t_end = time.monotonic() + 2.0
    while present() and time.monotonic() < t_end: time.sleep(0.01)
lib = load_hid()
if lib is None: sys.exit("libhidapi not found")
lib.hid_open.restype = ctypes.c_void_p
lib.hid_open.argtypes = [ctypes.c_ushort, ctypes.c_ushort, ctypes.c_wchar_p]
lib.hid_read_timeout.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_int]
lib.hid_close.argtypes = [ctypes.c_void_p]
dev = None
while time.monotonic() - t_start < a.wait:
    dev = lib.hid_open(VID, PID, None)
    if dev: break
    time.sleep(0.02)
if not dev: print("NO DEVICE: hid_open failed for %04x:%04x within %.0f s" % (VID, PID, a.wait)); sys.exit(2)
print("hid_open ok %.3f s after the %s" % (time.monotonic() - t_start, "reset line command returned" if a.reset else "script start"))
buf = ctypes.create_string_buffer(64)
text, reports, bad, strings_ok, cur = "", 0, 0, 0, ""
t0 = time.monotonic(); first = None
while time.monotonic() - t0 < 60 and strings_ok < a.strings:
    n = lib.hid_read_timeout(dev, buf, 64, 500)
    if n <= 0: continue
    r = buf.raw[:n]; reports += 1
    if first is None: first = time.monotonic() - t_start; print("first report %.3f s after start" % first)
    if n != 8 or any(r[3:]) or r[1] != 0: bad += 1; continue
    if r[2] == 0: continue                     # key up
    c = decode(r[0], r[2])
    if c == "\n":
        ok = cur == a.expect
        print("typed: %r %s" % (cur, "match" if ok else "MISMATCH")); strings_ok = strings_ok + 1 if ok else 0
        cur = ""
    else:
        cur += c
lib.hid_close(dev)
print("reports=%d malformed=%d strings_matched=%d of %d" % (reports, bad, strings_ok, a.strings))
ok = strings_ok >= a.strings and bad == 0
print("RESULT:", "PASS" if ok else "FAIL"); sys.exit(0 if ok else 1)
