#!/usr/bin/env python3
"""Count what the LP-AM243 console sends in a time window, for checks against a known rate.
serial_count.py <secs> <log> [--port <port> or FRL_PORT] [--baud 115200]
Writes every line with its arrival time (s since the start) to <log> and prints BYTES <n> LINES <n> SECS <t>. Needs pyserial (use /usr/bin/python3)."""
import argparse, os, subprocess, sys, time
import serial

a = argparse.ArgumentParser()
a.add_argument("secs", type=float)
a.add_argument("log")
def _port():  # FRL_PORT, else FRL_PROBE (or AM243X_SERIAL), else this bench's own probe from the git-ignored settings file (tools/frl/labprobe.py), else none
    if os.environ.get("FRL_PORT"): return os.environ["FRL_PORT"]
    lab = os.environ.get("FRL_PROBE") or os.environ.get("AM243X_SERIAL") or subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools", "frl", "labprobe.py"), "am243x"], capture_output=True, text=True).stdout.strip()
    return "/dev/cu.usbmodem%s1" % lab if lab else None
a.add_argument("--port", default=_port(), required=_port() is None, help="the probe's second serial port (ls /dev/cu.usbmodem*), or set FRL_PORT")
a.add_argument("--baud", type=int, default=115200)
args = a.parse_args()
n = lines = bad = 0
buf = b""
with serial.Serial(args.port, args.baud, timeout=0.2) as port, open(args.log, "w") as out:
    time.sleep(0.3)
    port.reset_input_buffer()
    t0 = time.time()
    while time.time() - t0 < args.secs:
        d = port.read(4096)
        if not d:
            continue
        t = time.time() - t0
        n += len(d)
        buf += d
        while b"\n" in buf:
            ln, buf = buf.split(b"\n", 1)
            ok = ln.startswith(b"BUSY up ") and ln.endswith(b"\r")
            lines += 1
            bad += 0 if ok else 1
            out.write(f"{t:.3f} {'ok ' if ok else 'BAD'} {ln.decode('ascii', 'replace').strip()}\n")
    el = time.time() - t0
print(f"BYTES {n} LINES {lines} NOT_WELL_FORMED {bad} SECS {el:.2f}")
