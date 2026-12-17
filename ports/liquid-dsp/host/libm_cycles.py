#!/usr/bin/env python3
"""Ask the diagnostic image (build with EXTRA=-DLD_LIBM_TIMING) for cycles per libm call: libm_cycles.py <probe serial>"""
import sys, time, serial
s = serial.Serial("/dev/cu.usbmodem%s1" % sys.argv[1], 2000000, timeout=2)
s.reset_input_buffer(); s.write(b"M"); buf = b""; t0 = time.time()
while b"K\n" not in buf and time.time() - t0 < 30:
    buf += s.read(1024)
print(buf.decode())
