#!/usr/bin/env python3
"""Hold the probe's serial port open, optionally reset the board with OpenOCD, and save N complete rounds of the IOMUX probe.
Usage: capture.py --serial <probe serial> --rounds 3 --out logs/run1.txt [--reset-cmd 'openocd ... ']
Needs pyserial. The port is /dev/cu.usbmodem<serial>1."""
import argparse, sys, time, serial
ap = argparse.ArgumentParser()
ap.add_argument("--serial", required=True); ap.add_argument("--rounds", type=int, default=3)
ap.add_argument("--out", required=True); ap.add_argument("--timeout", type=float, default=90)
a = ap.parse_args()
s = serial.Serial("/dev/cu.usbmodem%s1" % a.serial, 115200, timeout=0.2)
s.reset_input_buffer()
t0 = time.time(); got = 0; text = []; buf = b""
while time.time() - t0 < a.timeout and got < a.rounds:
    buf += s.read(512)
    while b"\n" in buf:
        line, buf = buf.split(b"\n", 1)
        l = line.decode("ascii", "replace").rstrip("\r")
        text.append("%7.2f %s" % (time.time() - t0, l))
        if l.startswith("ENDROUND"): got += 1
open(a.out, "w").write("\n".join(text) + "\n")
print("rounds seen: %d of %d, %d lines -> %s" % (got, a.rounds, len(text), a.out))
sys.exit(0 if got >= a.rounds else 1)
