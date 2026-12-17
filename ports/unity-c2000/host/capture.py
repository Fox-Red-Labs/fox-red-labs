#!/usr/bin/env python3
"""Capture one run of a Unity suite on the LAUNCHXL-F2800137.
  python3 -I host/capture.py <serial port> <probe serial> <log file>
Opens the probe's serial port and keeps it open, resets the chip through the probe (host/reset.js),
and records every line until '#FRL END' has arrived (or 60 s pass). Each log line is the board's text; the first line of the
log says how long the reset script took. Exit 0 when '#FRL END' arrived, 1 otherwise. Needs pyserial."""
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
subprocess.run([ccs_run_sh(), os.path.join(HERE, "reset.js")],
               env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=180)
t_reset = time.monotonic()
buf = b""; lines = []; done = False
end = time.monotonic() + 60
while time.monotonic() < end and not done:
    buf += s.read(512)
    while b"\n" in buf:
        l, buf = buf.split(b"\n", 1)
        l = l.decode("latin1").rstrip("\r")
        lines.append(l)
        if l.startswith("#FRL END"): done = True
with open(log, "w") as f:
    f.write("# reset script took %.1f s; the run took %.1f s after it returned\n" % (t_reset - t0, time.monotonic() - t_reset))
    f.write("\n".join(lines) + "\n")
print("run finished" if done else "NO END LINE")
sys.exit(0 if done else 1)
