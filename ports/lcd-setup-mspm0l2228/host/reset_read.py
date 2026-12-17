#!/usr/bin/env python3
"""Pulse nRST once through the probe and print the console for N seconds:  python3 reset_read.py <probe serial> [seconds]"""
import sys, time, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import console, powerloss
serial = sys.argv[1]; secs = float(sys.argv[2]) if len(sys.argv) > 2 else 4
fd = console.open_port(console.port(serial)); o = powerloss.Ocd(serial)
powerloss.drain(fd); o.reset()
end = time.time() + secs
while time.time() < end:
    d = console.read_some(fd, 0.2)
    if d: sys.stdout.write(d.decode("latin1")); sys.stdout.flush()
o.close()
