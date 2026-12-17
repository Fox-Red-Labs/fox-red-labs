#!/usr/bin/env python3
"""Print what the application sends on the probe's serial port.   python3 host/listen.py <port> <seconds> [log file]   (115200 8N1)
Exit 0 if at least one line starting 'APP ' arrived, 1 otherwise. Prints the first and last 'APP ' line."""
import sys, time, serial
port, secs = sys.argv[1], float(sys.argv[2])
s = serial.Serial(port, 115200, timeout=0.1)
end = time.monotonic() + secs; buf = b""; lines = []
while time.monotonic() < end:
    buf += s.read(256)
    while b"\n" in buf:
        l, buf = buf.split(b"\n", 1)
        l = l.decode("latin1").strip()
        if l: lines.append(l)
app = [l for l in lines if l.startswith("APP ")]
if len(sys.argv) > 3: open(sys.argv[3], "w").write("\n".join(lines) + "\n")
print("%d lines, %d APP lines" % (len(lines), len(app)))
for l in (app[:1] + app[-1:]): print(l)
sys.exit(0 if app else 1)
