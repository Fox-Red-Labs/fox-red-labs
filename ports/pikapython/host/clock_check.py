#!/usr/bin/env python3
"""Compare the board's millisecond counter (SysTick) with the Mac's clock over one 24-second program (t_bench).
  python host/clock_check.py --port /dev/cu.usbmodem<probe serial>1 [--log FILE]"""
import argparse, re, sys, time
import serial
ap = argparse.ArgumentParser(); ap.add_argument("--port", required=True); ap.add_argument("--log"); a = ap.parse_args()
s = serial.Serial(a.port, 921600, timeout=0.05); s.reset_input_buffer()
buf = b""; t0 = time.monotonic(); s.write(b"t_bench\n")
while b"@@END" not in buf or not buf.endswith(b"\n"):
    buf += s.read(4096)
    if time.monotonic() - t0 > 90: break
t1 = time.monotonic()
m = re.search(rb"@@END t_bench .* ms=(\d+)", buf)
board = int(m.group(1)); host = (t1 - t0) * 1000
line = "board counter %d ms, Mac clock %.0f ms from the command sent to @@END read, difference %.2f percent" % (board, host, 100 * (host - board) / board)
print(line)
if a.log: open(a.log, "w").write(line + "\n")
