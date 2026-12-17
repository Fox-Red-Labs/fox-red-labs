#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""One run of the TF-M test: hold the console open, reset the board with xds110reset, read until DONE or timeout, grade.
   python3 host/run.py --port /dev/cu.usbmodem<probe serial>1 --probe <probe serial> --log logs/run1.log [--expect 10]
   xds110reset comes from XDS110RESET, or from CCStudio under /Applications/ti or ~/ti (ccs*/ccs/ccs_base/common/uscif/xds110/xds110reset)."""
import argparse, os, re, subprocess, sys, time
import serial
import glob
_sub = "ccs/ccs_base/common/uscif/xds110/xds110reset"
_hits = sorted(glob.glob("/Applications/ti/ccs*/" + _sub) + glob.glob(os.path.expanduser("~/ti/ccs*/") + _sub))
XDS = os.environ.get("XDS110RESET") or (_hits[-1] if _hits else "xds110reset")
ap = argparse.ArgumentParser(); ap.add_argument("--port", required=True); ap.add_argument("--probe", required=True)
ap.add_argument("--log", required=True); ap.add_argument("--timeout", type=float, default=15); ap.add_argument("--expect", type=int, default=10)
a = ap.parse_args(); t0 = time.time()
s = serial.Serial(a.port, 115200, timeout=0.1); s.reset_input_buffer()
r = subprocess.run([XDS, "-s", a.probe, "-a", "toggle", "-d", "200"], capture_output=True, text=True)
print("reset rc", r.returncode)
buf = b""
while time.time() - t0 < a.timeout and b"DONE" not in buf: buf += s.read(512)
s.close(); text = buf.decode("ascii", "replace").replace("\r", "")
os.makedirs(os.path.dirname(os.path.abspath(a.log)), exist_ok=True); open(a.log, "w").write(text)
chk = [l for l in text.splitlines() if l.startswith("CHK ")]; p = sum(" PASS " in l for l in chk)
ok = len(chk) == a.expect and p == len(chk) and "DONE" in text
print("checks", len(chk), "pass", p, "RUN", "OK" if ok else "FAILED", "%.1f s" % (time.time() - t0)); sys.exit(0 if ok else 1)
