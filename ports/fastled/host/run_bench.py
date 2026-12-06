#!/usr/bin/env python3
"""Time the bench sketches from the host: reset the chip, read the S <n> and E <n> lines with a host clock, and print
microseconds and frames a second for 500 back-to-back shows. The board's own micros() is not used for the result.
  run_bench.py --port /dev/cu.usbmodemXXXX1 --board mspm0g3507 --probe XXXX --name fastled|neopixel [--runs 3]"""
import argparse, os, sys, time, json, pathlib, termios
ROOT = pathlib.Path(__file__).resolve().parents[3]
ap = argparse.ArgumentParser()
for k in ("port", "board", "probe", "name"): ap.add_argument("--" + k, required=True)
ap.add_argument("--runs", type=int, default=3); a = ap.parse_args()
fd = os.open(a.port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
at = termios.tcgetattr(fd); at[0] = at[1] = 0; at[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; at[3] = 0
at[4] = at[5] = termios.B115200; termios.tcsetattr(fd, termios.TCSANOW, at)
sys.path.insert(0, str(ROOT / "tools" / "frl")); import target
board = json.load(open(ROOT / "data" / "routes.json"))["boards"][a.board]
for run in range(1, a.runs + 1):
    termios.tcflush(fd, termios.TCIOFLUSH)
    target.run(board, a.probe, ["reset run"], timeout=60, halt_ok=False)
    buf = b""; stamps = {}; t0 = time.time(); seen = 0
    while time.time() - t0 < 40 and b"BENCH-DONE" not in buf:
        try: d = os.read(fd, 4096)
        except BlockingIOError: time.sleep(0.0005); continue
        now = time.time(); buf += d
        lines = buf.split(b"\n")
        for ln in lines[seen:-1]:
            t = ln.decode(errors="replace").strip().split()
            if len(t) == 2 and t[0] in ("S", "E"): stamps[(t[0], t[1])] = now
        seen = len(lines) - 1
    for n in ("8", "24", "100"):
        if ("S", n) in stamps and ("E", n) in stamps:
            us = (stamps[("E", n)] - stamps[("S", n)]) * 1e6 / 500
            print(f"run {run} B {a.name} {n} {us:.0f} {1e6 / us:.0f}", flush=True)
        else: print(f"run {run} B {a.name} {n} missing", flush=True)
