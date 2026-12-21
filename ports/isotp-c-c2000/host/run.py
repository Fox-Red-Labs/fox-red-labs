#!/usr/bin/env python3
"""Load an isotp-c RAM image into the LAUNCHXL-F2800137, start it and keep what it prints. Nothing is written to flash.
  python3 host/run.py <probe serial> <image.out> <log file> [serial port]
The serial port is opened before the load, so no line is missed. Takes the probe lock. Exit 0 on PASS, 1 on FAIL, 2 when no result arrived."""
import os, subprocess, sys, time
import serial
HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
probe, image, log = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3]
port = sys.argv[4] if len(sys.argv) > 4 else "/dev/cu.usbmodem%s1" % probe
runner = subprocess.run([sys.executable, os.path.join(REPO, "tools/frl/toolpath.py"), "ccs_scripting"], capture_output=True, text=True).stdout.strip()
load = [sys.executable, os.path.join(REPO, "tools/frl/lock.py"), "exec", "--serial", probe, "--op", "isotp RAM run", "--",
        runner, os.path.join(REPO, "ports/stream-scope-f2800137/host/load.js"), image]
s = serial.Serial(port, 115200, timeout=0.05); s.reset_input_buffer()
p = subprocess.Popen(load, env=dict(os.environ, FRL_PROBE=probe), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
buf, text, end = b"", None, time.monotonic() + 240
while time.monotonic() < end and text is None:
    buf += s.read(4096)
    i = buf.rfind(b"BEGIN isotp-c")                     # an image left running from before may print first
    if i >= 0 and b"IDLE" in buf[i:] and b"ISOTP CHECK:" in buf[i:]:
        text = buf[i:buf.index(b"IDLE", i)].decode("latin1").replace("\r", "")
    if p.poll() not in (None, 0): break
out = p.communicate(timeout=60)[0]
if text is None:
    print("no result; load said:\n" + out[-1500:] + "\nserial: " + buf[-400:].decode("latin1")); sys.exit(2)
open(log, "w").write(text)
print([l for l in text.splitlines() if l.startswith("ISOTP CHECK")][0])
sys.exit(0 if "ISOTP CHECK: PASS" in text else 1)
