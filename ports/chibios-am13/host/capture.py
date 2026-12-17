#!/usr/bin/env python3
"""Opens the probe's console port, sends 'R' (the image resets itself on it once its test run is over), and logs the next complete run:
everything from the first CHIBIOS BOOT line after the REBOOT line to the line CHIBIOS RT SUITE DONE (stage rt) or STAGE2 DONE (stage hal).
The port is held open the whole time, so no line is missed. Each line is stamped with the Mac clock in seconds since that BOOT line.
  python3 host/capture.py --port /dev/cu.usbmodem<probe serial>1 [--seconds 240] [--done "CHIBIOS RT SUITE DONE"] [--send R]"""
import argparse, sys, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True)
ap.add_argument("--seconds", type=float, default=240.0)
ap.add_argument("--done", default="CHIBIOS RT SUITE DONE")
ap.add_argument("--send", default="R")
a = ap.parse_args()

s = serial.Serial(a.port, 115200, timeout=0.2)
s.reset_input_buffer()
s.write(a.send.encode())
tstart = time.time()
t0 = None
seen_reboot = False
t_reboot = None
buf = b""
done = False
while time.time() - tstart < a.seconds and not done:
    buf += s.read(512)
    while b"\n" in buf:
        line, buf = buf.split(b"\n", 1)
        line = line.decode("ascii", "replace").rstrip("\r")
        if t0 is None:
            if line.startswith("REBOOT"):
                seen_reboot = True
                t_reboot = time.time()
            elif seen_reboot and "CHIBIOS BOOT" in line:
                t0 = time.time()
                print("# REBOOT line to BOOT line: %.2f s (the image waits 0.100 s after printing REBOOT)" % (time.time() - t_reboot))
                print("# the image reset itself on a console byte; times are Mac seconds after the CHIBIOS BOOT line")
                print("%7.2f %s" % (0.0, line))
            continue
        print("%7.2f %s" % (time.time() - t0, line))
        sys.stdout.flush()
        if a.done in line:
            done = True
            break
if not done:
    print("# TIMEOUT: no '%s' line within %.0f s" % (a.done, a.seconds))
    sys.exit(3)
