#!/usr/bin/env python3
"""Hold the board's application UART open, reset the chip, and print what the board says.

  python3 serial_capture.py --port /dev/cu.usbmodem<probe serial>1 --seconds 8 [--reset-cmd "<command>"] [--no-reset]

The port is opened before the reset so no byte is missed (never `stty -f` then `cat`). The reset command is yours:
UniFlash's xds110reset does it, `xds110reset -a toggle -d 100 -s <probe serial>`; with no --reset-cmd press the board's reset button
within the first second. Needs pyserial.
"""
import argparse, shlex, subprocess, threading, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True)
ap.add_argument("--seconds", type=float, default=8)
ap.add_argument("--reset-cmd", default=None)
ap.add_argument("--no-reset", action="store_true")
ap.add_argument("--baud", type=int, default=115200)
a = ap.parse_args()
s = serial.Serial(a.port, a.baud, timeout=0.1)
s.reset_input_buffer()
buf, t0 = bytearray(), time.time()

def reader():
    while time.time() - t0 < a.seconds + 1:
        buf.extend(s.read(256))
th = threading.Thread(target=reader); th.start()
if a.reset_cmd and not a.no_reset:
    time.sleep(0.5)
    r = subprocess.run(shlex.split(a.reset_cmd), capture_output=True, text=True)
    print(f"reset exit {r.returncode}", flush=True)
th.join()
s.close()
text = bytes(buf).decode("utf-8", "replace")
print(f"{len(buf)} bytes in {a.seconds:.0f} s")
for line in text.replace("\r", "").split("\n"):
    if line.strip():
        print(line)
