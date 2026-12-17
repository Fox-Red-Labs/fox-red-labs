#!/usr/bin/env python3
"""Hold the console port open, reset the board with xds110reset, print what the console says for N seconds.
Needs xds110reset on PATH or in XDS110RESET. Usage: boot_capture.py <probe serial> <seconds> <out file>"""
import os, shutil, subprocess, sys, time, serial
probe, secs, out = sys.argv[1], float(sys.argv[2]), sys.argv[3]
s = serial.Serial(f"/dev/cu.usbmodem{probe}1", 115200, timeout=0.2)
s.reset_input_buffer()
subprocess.run([os.environ.get("XDS110RESET") or shutil.which("xds110reset"), "-s", probe], capture_output=True, timeout=30)
t0 = time.time(); buf = b""
while time.time() - t0 < secs:
    buf += s.read(4096)
open(out, "wb").write(buf)
print(buf.decode("utf-8", "replace"))
