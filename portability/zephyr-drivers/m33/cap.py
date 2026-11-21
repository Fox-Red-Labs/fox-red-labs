#!/usr/bin/env python3
"""cap.py <port> <seconds> [baud]: hold the port open and print what arrives (macOS: never stty then cat)."""
import sys, time, serial
p = serial.Serial(sys.argv[1], int(sys.argv[3]) if len(sys.argv) > 3 else 115200, timeout=0.2)
end = time.time() + float(sys.argv[2]); out = b""
while time.time() < end:
    out += p.read(4096)
sys.stdout.write(out.decode("utf-8", "replace"))
