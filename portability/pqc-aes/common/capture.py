#!/usr/bin/env python3
"""Capture one bench report from a board's serial port.

    capture.py <serial device> <build id> <out .txt> [timeout seconds, default 300]

Reads at 115200 until it sees a report (BENCH START ... BENCH DONE) that carries "I,build,<build id>" and
"I,pass,1" (the first report after a fresh boot), so output from the previous program, which may still be
repeating its own report, is never saved, even when the previous program is the same image.
Writes the report to <out .txt> and every received line with its host time to <out>.stamps.txt.
With BENCH_ANY_PASS=1 any complete report from the build is taken (use only when the port was opened after a
fresh load, so nothing older can arrive). Exit 0 when the report was captured, 2 on time-out (whatever arrived is still saved, for diagnosis).
Touches nothing but the serial port."""
import os, select, sys, termios, time

dev, bid, out = sys.argv[1], sys.argv[2], sys.argv[3]
limit = float(sys.argv[4]) if len(sys.argv) > 4 else 300.0
fd = os.open(dev, os.O_RDONLY | os.O_NONBLOCK | os.O_NOCTTY)
a = termios.tcgetattr(fd)
a[4] = a[5] = termios.B115200
a[2] |= termios.CLOCAL | termios.CREAD
a[3] = a[0] = a[1] = 0
termios.tcsetattr(fd, termios.TCSANOW, a)
termios.tcflush(fd, termios.TCIFLUSH)
t0 = time.time(); buf = b""; part = b""; stamps = []
want = ("I,build," + bid).encode()
any_pass = os.environ.get("BENCH_ANY_PASS") == "1"

def report(b):
    # the first complete report from this build that is pass 1, i.e. printed right after a fresh boot
    # (a program that was already running repeats its report with pass 2, 3, ...; those are skipped)
    k = 0
    while True:
        k = b.find(want, k)
        if k < 0:
            return None
        s = b.rfind(b"BENCH START", 0, k)
        e = b.find(b"BENCH DONE", k)
        if s < 0 or e < 0:
            return None
        seg = b[s:e + 10]
        if any_pass or b"I,pass,1\r" in seg or b"I,pass,1\n" in seg:
            return seg
        k = e

rep = None
while time.time() - t0 < limit:
    if select.select([fd], [], [], 0.5)[0]:
        c = os.read(fd, 4096); now = time.time(); buf += c; part += c
        while b"\n" in part:
            line, part = part.split(b"\n", 1)
            stamps.append(f"{now - t0:.3f} {line.decode(errors='replace').rstrip()}")
        rep = report(buf)
        if rep:
            break
os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
open(out[:-4] + ".stamps.txt", "w").write("\n".join(stamps) + "\n")
if rep:
    open(out, "w").write(rep.decode(errors="replace").replace("\r", "") + "\n")
    print(f"captured {out} after {time.time() - t0:.0f} s")
    sys.exit(0)
open(out, "w").write("TIMED OUT: no report with I,build," + bid + "\n" + buf.decode(errors="replace").replace("\r", ""))
print(f"TIMED OUT after {limit:.0f} s: no report from build {bid}. Raw text saved in {out}")
sys.exit(2)
