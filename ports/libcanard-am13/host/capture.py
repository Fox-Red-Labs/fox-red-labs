#!/usr/bin/env python3
"""Opens the probe's console port, makes the chip reset itself (the byte 'R' in the image's idle loop starts a system reset), and logs every
line of the next boot, each with the Mac clock in seconds since the REBOOT line. The port is held open the whole time, so no line is missed.
Stops after the CANARD CHECK line and two IDLE lines (or after --seconds).
  python3 host/capture.py --port /dev/cu.usbmodem<probe serial>1 [--seconds 60]"""
import argparse, sys, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True)
ap.add_argument("--seconds", type=float, default=60.0)
a = ap.parse_args()

s = serial.Serial(a.port, 115200, timeout=0.2)
s.reset_input_buffer()
s.write(b"R")           # the image reads it between two IDLE lines (after its checks, if they are still running)
tstart = time.time()
t0 = None
buf = b""
passed = False
idle = 0
while time.time() - tstart < a.seconds:
    buf += s.read(512)
    while b"\n" in buf:
        line, buf = buf.split(b"\n", 1)
        line = line.decode("ascii", "replace").rstrip("\r")
        if t0 is None:
            if line.startswith("REBOOT"):
                t0 = time.time()
                print("# the image printed REBOOT and reset itself; times are Mac seconds after that line")
                print("%7.2f %s" % (0.0, line))
            continue
        print("%7.2f %s" % (time.time() - t0, line))
        sys.stdout.flush()
        if line.startswith("CANARD CHECK"):
            passed = True
        elif passed and line.startswith("IDLE"):
            idle += 1
    if passed and idle >= 2:
        break
s.close()
if t0 is None:
    print("# no REBOOT line in %.0f s" % a.seconds)
    sys.exit(2)
if not passed:
    print("# no CANARD CHECK line in %.0f s" % a.seconds)
    sys.exit(1)
