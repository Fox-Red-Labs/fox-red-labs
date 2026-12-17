#!/usr/bin/env python3
"""Capture one run of the self-checking littlefs image on the LAUNCHXL-F2800137.
  python3 -I host/capture.py <serial port> <probe serial> <log file> [image file]
Opens the probe's serial port and keeps it open, resets the chip through the probe (host/reset.js),
and records every line until 'LITTLEFS CHECK:' and 'IMGEND' have arrived and two IDLE lines followed (or 180 s pass).
Each log line is the board's text with the Mac's seconds since the reset script returned in front.
The 'IMG <offset> <hex>' lines are the RAM block device; with an image file given, they are written there as octets.
Exit 0 on PASS, 1 otherwise."""
import os, subprocess, sys, time
import serial
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from ccs_find import ccs_run_sh
port, probe, log = sys.argv[1], sys.argv[2], sys.argv[3]
imgfile = sys.argv[4] if len(sys.argv) > 4 else None
s = serial.Serial(port, 115200, timeout=0.05)
s.reset_input_buffer()
env = dict(os.environ, FRL_PROBE=probe)
t0 = time.monotonic()
def ccs_busy():   # another CCS scripting run (they share one scripting host; two at once end in 'Module Closed')
    out = subprocess.run(["ps", "-axo", "command"], stdout=subprocess.PIPE).stdout.decode("latin1")
    return "scripting/launcher.mjs" in out
for attempt in range(8):
    for _ in range(90):
        if not ccs_busy(): break
        time.sleep(2)
    r = subprocess.run([ccs_run_sh(), os.path.join(HERE, "reset.js")],
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180)
    if b"reset done" in r.stdout: break
    print("reset attempt %d failed" % (attempt + 1)); time.sleep(5)
t_reset = time.monotonic()
buf = b""; lines = []; result = None; idle = 0; imgend = False
end = time.monotonic() + 180
while time.monotonic() < end:
    buf += s.read(512)
    while b"\n" in buf:
        l, buf = buf.split(b"\n", 1)
        l = l.decode("latin1").rstrip("\r")
        lines.append("%7.2f %s" % (time.monotonic() - t_reset, l))
        if l.startswith("LITTLEFS CHECK:"): result = l
        elif l.startswith("IMGEND"): imgend = True
        elif result and imgend and l.startswith("IDLE"): idle += 1
    if result and imgend and idle >= 2: break
with open(log, "w") as f:
    f.write("# reset script took %.1f s (%d attempt%s); times are Mac seconds after it returned (the image starts about 0.2 s after reset)\n" % (t_reset - t0, attempt + 1, "" if attempt == 0 else "s"))
    f.write("\n".join(lines) + "\n")
if imgfile:
    img = bytearray()
    for l in lines:
        p = l.split(None, 3)
        if len(p) == 4 and p[1] == "IMG":
            if int(p[2], 16) != len(img): img = None; break
            img += bytes.fromhex(p[3].strip())
    if img: open(imgfile, "wb").write(img)
    else: print("image lines incomplete or out of order")
print(result or "NO RESULT LINE")
sys.exit(0 if result and "PASS" in result else 1)
