#!/usr/bin/env python3
"""capture.py <port> <log> [seconds]: hold the console port open, send 'R' (the image resets itself), keep every line after REBOOT up to DONE."""
import sys, time, serial
s = serial.Serial(sys.argv[1], 115200, timeout=0.2); s.reset_input_buffer(); s.write(b"R")
end = time.time() + float(sys.argv[3] if len(sys.argv) > 3 else 90); buf = b""; on = False; out = []
while time.time() < end:
    buf += s.read(512)
    while b"\n" in buf:
        l, buf = buf.split(b"\n", 1); l = l.decode("ascii", "replace").rstrip("\r")
        if l.startswith("REBOOT"): on = True; continue
        if on: out.append(l)
        if on and l == "DONE": end = 0
open(sys.argv[2], "w").write("\n".join(out) + "\n")
