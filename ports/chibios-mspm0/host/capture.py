#!/usr/bin/env python3
"""Opens the probe's console port, pulses the probe's reset line (xds110reset), and logs the next complete run: everything from the first
"CHIBIOS BOOT" line to the line given by --done. The port is held open the whole time. Each line is stamped with the Mac clock in seconds since the BOOT line.
  python3 host/capture.py --port /dev/cu.usbmodem<serial>1 --probe <serial> [--seconds 240] [--done "CHIBIOS RT SUITE DONE"] [--noreset]"""
import argparse, subprocess, sys, time
import serial

XDS110RESET = "/Applications/ti/uniflash_9.6.0/simplelink/imagecreator/bin/xds110reset"
ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True)
ap.add_argument("--probe", required=True)
ap.add_argument("--seconds", type=float, default=240.0)
ap.add_argument("--done", default="CHIBIOS RT SUITE DONE")
ap.add_argument("--boot", default="CHIBIOS BOOT")
ap.add_argument("--noreset", action="store_true")
a = ap.parse_args()

s = serial.Serial(a.port, 115200, timeout=0.2)
s.reset_input_buffer()
if not a.noreset:
    subprocess.run([XDS110RESET, "-s", a.probe], capture_output=True, text=True, timeout=30)
tstart = time.time()
t0 = None
buf = b""
done = False
while time.time() - tstart < a.seconds and not done:
    buf += s.read(512)
    while b"\n" in buf:
        line, buf = buf.split(b"\n", 1)
        line = line.decode("ascii", "replace").rstrip("\r")
        if t0 is None:
            if a.boot in line:
                t0 = time.time()
                print("# reset line pulsed %.2f s before the BOOT line; times are Mac seconds after it" % (t0 - tstart))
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
