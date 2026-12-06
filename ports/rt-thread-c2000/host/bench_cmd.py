#!/usr/bin/env python3
"""Send shell commands to the board and print each answer; holds the port open for the whole run.
  /usr/bin/python3 host/bench_cmd.py /dev/cu.usbmodem<serial>1 [--reset] "yield_bench 2000" "yield_bench 2000 1"
--reset  System-Reset the chip first (host/reset.js)."""
import os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ccs_find import ccs_run_sh
import serial
port = sys.argv[1]
HERE = os.path.dirname(os.path.abspath(__file__))
s = serial.Serial(port, 115200, timeout=0.05)
def until_prompt(timeout):
    buf = ""; end = time.monotonic() + timeout
    while time.monotonic() < end:
        buf += s.read(512).decode("latin1")
        if buf.endswith("msh >"): break
    return buf
args = [a for a in sys.argv[2:] if a != "--reset"]
if "--reset" in sys.argv:
    s.reset_input_buffer()
    subprocess.run([ccs_run_sh(), HERE + "/reset.js"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    until_prompt(10)
for cmd in args:
    s.reset_input_buffer()
    for ch in cmd + "\r":
        s.write(ch.encode()); s.flush(); time.sleep(0.004)
    out = until_prompt(30).replace("\r", "")
    print("msh >" + out.replace("msh >", "").strip())
