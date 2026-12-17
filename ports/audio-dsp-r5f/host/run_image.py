#!/usr/bin/env python3
"""Load one RAM image on the LP-AM243 (R5F core 0) with tools/ram_run.js and collect its console to DONE.
usage: run_image.py <image.out> <log> [--timeout 240]
The serial port is opened before the load and held open for the whole run. RAM only: nothing is written to flash."""
import os, subprocess, sys, time, argparse
import termios, select
HERE = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
CCS_RUN = os.environ.get("FRL_CCS_RUN")  # path of your CCStudio install's ccs/scripting/run.sh; no default
RAM_RUN = os.environ.get("FRL_RAM_RUN", HERE + "/tools/ram_run.js")  # a copy with a longer scripting timeout helps when the Mac is loaded
ap = argparse.ArgumentParser(); ap.add_argument("image"); ap.add_argument("log"); ap.add_argument("--timeout", type=float, default=240)
ap.add_argument("--port", default=os.environ.get("FRL_PORT"), help="the probe's console serial port, e.g. /dev/cu.usbmodem<probe serial>1"); a = ap.parse_args()
if not a.port: sys.exit("set FRL_PORT or pass --port: the probe's console serial port")
if not CCS_RUN or not os.path.exists(CCS_RUN): sys.exit("set FRL_CCS_RUN to your CCStudio install's ccs/scripting/run.sh")
fd = os.open(a.port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
at = termios.tcgetattr(fd)
at[0] = 0; at[1] = 0; at[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; at[3] = 0
at[4] = at[5] = termios.B115200; at[6][termios.VMIN] = 0; at[6][termios.VTIME] = 0
termios.tcsetattr(fd, termios.TCSANOW, at); termios.tcflush(fd, termios.TCIFLUSH)
def rd():
    r, _, _ = select.select([fd], [], [], 0.2)
    return os.read(fd, 4096) if r else b""
t0 = time.monotonic()
r = subprocess.run([CCS_RUN, RAM_RUN, a.image], capture_output=True, text=True, timeout=600)
if "FRL_RUN" not in r.stdout:
    sys.exit("load failed:\n" + r.stdout[-800:] + r.stderr[-800:])
buf = b""; log = open(a.log, "w"); done = False; lines = 0
while time.monotonic() - t0 < a.timeout:
    buf += rd()
    while b"\n" in buf:
        l, buf = buf.split(b"\n", 1); l = l.decode("latin-1").rstrip("\r")
        log.write(l + "\n"); log.flush(); lines += 1
        if l.startswith("DONE"): done = True
    if done: break
log.close(); os.close(fd)
print("%s: %d lines, %s, %.1f s" % (os.path.basename(a.image), lines, "DONE" if done else "TIMEOUT", time.monotonic() - t0))
sys.exit(0 if done else 1)
