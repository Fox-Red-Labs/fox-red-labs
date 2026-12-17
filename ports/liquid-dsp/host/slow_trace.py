#!/usr/bin/env python3
"""Drive the diag image (VARIANT=diag) over the console and write its answers to stdout.
  slow_trace.py --serial <probe serial> --cmds F,P,M,R,W      (each letter: send the byte, read until the board's 'K' line; 'R' waits for 'B end')
Port: /dev/cu.usbmodem<serial>1, held open with pyserial for the whole run."""
import argparse, sys, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument("--serial", required=True)
ap.add_argument("--cmds", default="F,P,M,R,W")
a = ap.parse_args()
s = serial.Serial("/dev/cu.usbmodem%s1" % a.serial, 2000000, timeout=2)
s.reset_input_buffer()
for c in a.cmds.split(","):
    s.reset_input_buffer()
    s.write(c.encode())
    until = b"B end\nK\n" if c == "R" else b"K\n"
    buf, t0 = b"", time.time()
    while time.time() - t0 < 120 and until not in buf:
        buf += s.read(4096)
    if until not in buf:
        print("TIMEOUT after %r: %r" % (c, buf[-300:])); sys.exit(1)
    print("# cmd %s" % c)
    sys.stdout.write(buf.decode(errors="replace"))
s.close()
