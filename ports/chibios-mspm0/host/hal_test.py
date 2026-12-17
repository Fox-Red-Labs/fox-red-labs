#!/usr/bin/env python3
"""Drives the stage 2 image (HAL port skeleton) over the probe's console port and prints pass counts.
  python3 host/hal_test.py --port /dev/cu.usbmodem<probe serial>1 [--suite-log logs/hal-suite1.txt]
Steps: (1) a pulse on the probe's reset line restarts the chip; the PAL check lines are read; (2) echo tests, all through the interrupt-driven SERIAL driver:
1,024 bytes in 64-byte chunks (each chunk read back before the next is sent), a 4,096-byte burst written at once, and 256 single-byte
writes; the host compares every byte; (3) 0xFD asks for the image's byte count and line error flags; (4) 0xFE runs ChibiOS's RT test suite
with its report going out through the same driver. Exit status 0 when every step passed. The pattern bytes are 0..252 (0xFD, 0xFE and 0xFF are commands)."""
import argparse, re, subprocess, sys, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True)
ap.add_argument("--probe", required=True)
ap.add_argument("--suite-log", default=None)
ap.add_argument("--no-suite", action="store_true")
a = ap.parse_args()
s = serial.Serial(a.port, 115200, timeout=0.05)

def readline(timeout):
    t = time.time(); buf = b""
    while time.time() - t < timeout:
        c = s.read(1)
        if c:
            buf += c
            if c == b"\n":
                return buf.decode("ascii", "replace").rstrip("\r\n")
    return None

def read_exact(n, timeout):
    t = time.time(); buf = b""
    while len(buf) < n and time.time() - t < timeout:
        buf += s.read(n - len(buf))
    return buf

def pattern(n, off=0):
    return bytes((off + i) % 253 for i in range(n))

s.reset_input_buffer()
subprocess.run(["/Applications/ti/uniflash_9.6.0/simplelink/imagecreator/bin/xds110reset", "-s", a.probe], capture_output=True, text=True, timeout=30)   # reset line
ok = True
lines = []
t0 = time.time(); seen = False
while time.time() - t0 < 20:
    l = readline(1)
    if l is None: continue
    if "CHIBIOS HAL BOOT" in l: seen = True
    if seen and l:
        print(l); lines.append(l)
        if l.startswith("ECHO READY"): break
pal = [l for l in lines if l.startswith("PAL CHECKS")]
m = re.match(r"PAL CHECKS total=(\d+) failed=(\d+)", pal[0]) if pal else None
pal_total, pal_fail = (int(m.group(1)), int(m.group(2))) if m else (0, -1)
if "ECHO READY" not in "\n".join(lines): print("FAIL no ECHO READY line"); sys.exit(2)

errs = 0; sent = 0
for i in range(16):                      # 1,024 bytes, 64 at a time
    p = pattern(64, i * 64); s.write(p); r = read_exact(64, 2); sent += 64
    errs += sum(1 for x, y in zip(p, r) if x != y) + abs(64 - len(r))
print("ECHO chunks64 sent=%d errors=%d" % (sent, errs))
p = pattern(4096, 7); s.write(p); r = read_exact(4096, 10); e2 = sum(1 for x, y in zip(p, r) if x != y) + abs(4096 - len(r)); errs += e2; sent += 4096
print("ECHO burst4096 sent=4096 errors=%d" % e2)
e3 = 0
for i in range(256):
    b = bytes([i % 253]); s.write(b); r = read_exact(1, 1); e3 += (r != b)
errs += e3; sent += 256
print("ECHO single256 sent=256 errors=%d" % e3)
s.write(b"\xfd")
st = readline(3)
print(st)
m = re.match(r"ECHO STATS rx=(\d+) flags=0x([0-9a-f]+)", st or "")
rx = int(m.group(1)) if m else -1; flags = int(m.group(2), 16) if m else -1
print("STAGE2 ECHO bytes=%d errors=%d image_rx=%d line_error_flags=0x%x" % (sent, errs, rx, max(flags, 0)))
echo_ok = errs == 0 and rx == sent and flags == 0

suite_ok = None; cases = bad = 0
if not a.no_suite:
    s.write(b"\xfe")
    out = []
    t0 = time.time()
    while time.time() - t0 < 240:
        l = readline(2)
        if l is None: continue
        out.append("%7.2f %s" % (time.time() - t0, l))
        if "STAGE2 SUITE DONE" in l: break
    if a.suite_log:
        open(a.suite_log, "w").write("\n".join(out) + "\n")
    cases = sum(1 for l in out if "--- Result: SUCCESS" in l); bad = sum(1 for l in out if "--- Result: FAILURE" in l)
    suite_ok = any("Final result: SUCCESS" in l for l in out) and bad == 0 and cases > 0
    print("STAGE2 SUITE cases=%d success=%d failure=%d final=%s" % (cases + bad, cases, bad, "SUCCESS" if suite_ok else "FAIL"))
good = pal_fail == 0 and pal_total > 0 and echo_ok and (suite_ok is not False)
print("STAGE2 RESULT pal_checks=%d pal_failed=%d echo_bytes=%d echo_errors=%d suite_cases=%d suite_failed=%d %s" %
      (pal_total, pal_fail, sent, errs, cases + bad, bad, "PASS" if good else "FAIL"))
sys.exit(0 if good else 1)
