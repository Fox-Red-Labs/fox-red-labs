#!/usr/bin/env python3
"""ST1 test host side: open the console, load the image into RAM and start it (c2krun.js go, under the probe lock),
keep every console line with the Mac's time until END or the time limit.
  FRL_PROBE=<probe serial> python3 st1_run.py <st1.out> <serial port> <log file> [--secs 60]"""
import os, subprocess, sys, time, glob
import serial
out, port, logf = sys.argv[1:4]
secs = int(sys.argv[sys.argv.index("--secs") + 1]) if "--secs" in sys.argv else 60
REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../.."))
ccs = sorted(glob.glob("/Applications/ti/ccs*/ccs/scripting/run.sh"))[-1]
s = serial.Serial(port, 115200, timeout=0.05); s.reset_input_buffer()
t0 = time.monotonic()
p = subprocess.run([sys.executable, REPO + "/tools/frl/lock.py", "exec", "--serial", os.environ["FRL_PROBE"], "--",
                    ccs, REPO + "/c2000-launchpad/tools/c2krun.js", out, "go"], capture_output=True, text=True, timeout=240)
buf = ""; lines = []
with open(logf, "w") as f:
    f.write("# image %s\n# load: exit %d, %.1f s, %s\n" % (out, p.returncode, time.monotonic() - t0, (p.stdout + p.stderr).strip().replace("\n", " | ")[-200:]))
    end = time.monotonic() + secs
    while time.monotonic() < end and "END" not in [l for _, l in lines]:
        buf += s.read(512).decode("latin1").replace("\r", "")
        while "\n" in buf:
            l, buf = buf.split("\n", 1)
            lines.append((time.monotonic() - t0, l)); f.write("%7.2f %s\n" % lines[-1]); f.flush()
    f.write("# tail without newline: %r\n" % buf[-120:])
for _, l in lines:
    if l[:2] in ("B ", "C ", "F ", "N ", "S ") or l == "END" or l.startswith("STOP"): print(l)
last = [l for _, l in lines if l.startswith("T t=")]
print(last[-1] if last else "no status line")
