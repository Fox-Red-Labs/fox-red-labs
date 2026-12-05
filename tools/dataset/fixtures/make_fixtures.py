#!/usr/bin/env python3
"""Write a synthetic board log and its key-press file, for testing the dataset tools with no board.

The data is made up (sine waves plus noise in BMI160 raw counts, 16,384 counts per g), not
recorded from a sensor. It has the faults a real log has: a boot line, a cut-off line, a
35 ms stall reported as "# overrun 3", and rows with no label between classes.

  python3 make_fixtures.py                       # the committed fixture: stream_bmi160.txt + keys.txt
  python3 make_fixtures.py --seconds 40 --repeats 1 --seed 7 --out /tmp/s7   # longer sessions for a training smoke test

Standard library only. Same seed, same bytes.
"""
import argparse
import math
import os
import random

CLASSES = [("i", "idle"), ("s", "shake"), ("c", "circle")]


def sample(cls, t, rnd):
    g = 16384
    n = lambda s: int(rnd.gauss(0, s))
    if cls == "none":                               # hand near the board between classes
        return [n(400) + 300, n(400) - 200, g + n(400), n(150), n(150), n(150)]
    if cls == "idle":
        return [n(60) + 300, n(60) - 200, g + n(60), n(10), n(10), n(10)]
    if cls == "shake":
        w = math.sin(2 * math.pi * 4.0 * t)
        return [int(9000 * w) + n(300), n(200), g + n(300), n(80), n(80), int(3000 * math.cos(2 * math.pi * 4.0 * t)) + n(80)]
    a = 2 * math.pi * 1.2 * t                       # circle
    return [int(5000 * math.sin(a)) + n(150), int(5000 * math.cos(a)) + n(150), g + n(150),
            int(2000 * math.cos(a)) + n(50), int(-2000 * math.sin(a)) + n(50), n(50)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--seconds", type=float, default=3.0, help="seconds per class segment")
    ap.add_argument("--gap", type=float, default=0.5, help="seconds of unlabeled rows between segments")
    ap.add_argument("--repeats", type=int, default=3, help="times through idle, shake, circle")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--out", default=os.path.dirname(os.path.abspath(__file__)), help="output folder")
    ap.add_argument("--stall-at", type=float, default=5.0, help="board time (s) of one 35 ms stall; negative for none")
    a = ap.parse_args()
    rnd = random.Random(a.seed)
    os.makedirs(a.out, exist_ok=True)
    lines = ["MSPM0 dataset-stream build 1", "# dataset-stream v1 rate_hz=100 sensor=bmi160", "t_ms,ax,ay,az,gx,gy,gz"]
    keys = []
    slot = 0
    plan = []
    for _ in range(a.repeats):
        for k, c in CLASSES:
            plan.append((" ", "none", a.gap))
            plan.append((k, c, a.seconds))
    plan.append((" ", "none", a.gap))
    stalled = False
    cut_done = False
    for k, c, secs in plan:
        keys.append(f"{len(lines)} {k}")
        for _ in range(int(round(secs * 100))):
            t = slot / 100.0
            if not stalled and 0 <= a.stall_at <= t:
                slot += 3                            # three slots skipped by the board
                lines.append("# overrun 3")
                stalled = True
                t = slot / 100.0
            v = sample(c, t, rnd)
            line = ",".join(str(x) for x in [slot * 10] + v)
            if c != "none" and not cut_done and t > 2.0:
                lines.append(line[: len(line) // 2])   # a line cut off mid-way, as after a USB hiccup
                cut_done = True
            lines.append(line)
            slot += 1
    with open(os.path.join(a.out, "stream_bmi160.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    with open(os.path.join(a.out, "keys.txt"), "w") as f:
        f.write("# <line number> <key>: replayed key presses for stream_bmi160.txt\n")
        f.write("\n".join(keys) + "\n")
    print(f"wrote {len(lines)} lines and {len(keys)} key presses to {a.out}")


if __name__ == "__main__":
    main()
