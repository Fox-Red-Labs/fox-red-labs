#!/usr/bin/env python3
"""Capture one run of the self-checking CANopenNode image on the LAUNCHXL-F2800137.
  python3 -I host/capture.py <serial port> <probe serial> <log file>
Opens the probe's serial port and keeps it open, resets the chip through the probe (host/reset.js, under the probe lock),
and records every line until 'CANOPEN CHECK:' has arrived and two IDLE lines followed it (or 90 s pass).
Each log line is the board's text with the Mac's seconds since the reset script returned in front. Exit 0 on PASS, 1 otherwise."""
import os, subprocess, sys, time
import serial
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from ccs_find import ccs_run_sh
port, probe, log = sys.argv[1], sys.argv[2], sys.argv[3]
repo = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
s = serial.Serial(port, 115200, timeout=0.05)
s.reset_input_buffer()
env = dict(os.environ, FRL_PROBE=probe)
t0 = time.monotonic()
subprocess.run([sys.executable, os.path.join(repo, "tools/frl/lock.py"), "exec", "--serial", probe, "--", ccs_run_sh(), os.path.join(HERE, "reset.js")],
               env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=180)
t_reset = time.monotonic()
buf = b""; lines = []; result = None; idle = 0
end = time.monotonic() + 90
while time.monotonic() < end:
    buf += s.read(512)
    while b"\n" in buf:
        l, buf = buf.split(b"\n", 1)
        l = l.decode("latin1").rstrip("\r")
        lines.append("%7.2f %s" % (time.monotonic() - t_reset, l))
        if l.startswith("CANOPEN CHECK:"): result = l
        elif result and l.startswith("IDLE"): idle += 1
    if result and idle >= 2: break
with open(log, "w") as f:
    f.write("# reset script took %.1f s; times are Mac seconds after it returned (the image starts about 0.2 s after reset)\n" % (t_reset - t0))
    f.write("\n".join(lines) + "\n")
print(result or "NO RESULT LINE")
sys.exit(0 if result and "PASS" in result else 1)
