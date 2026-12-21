#!/usr/bin/env python3
"""Run the Ascon image 3 times and keep each console log. For a RAM image give --load, the command that loads and starts it;
without it the board is reset through its probe before each run (the image must already be in flash).
  python3 host/run.py --serial <probe serial> --board <id> [--load "<command>"] [--out logs]
Then: python3 host/expected.py --check logs/run-<board>-*.txt        Python standard library only. SPDX-License-Identifier: BSD-3-Clause"""
import argparse, pathlib, shlex, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "sensor-fusion-bench/host"))
import board_run as br

p = argparse.ArgumentParser()
p.add_argument("--serial", required=True); p.add_argument("--board", required=True); p.add_argument("--load")
p.add_argument("--out", default="logs"); p.add_argument("--timeout", type=float, default=60); p.add_argument("--runs", type=int, default=3)
a = p.parse_args()
xds = None if a.load else (br.find_xds110reset() or sys.exit("xds110reset not found: install CCStudio"))
fd, seen = br.open_port(f"/dev/cu.usbmodem{a.serial}1"), []
for k in range(1, a.runs + 1):
    lines, done = br.one_run(fd, a.serial, xds, a.timeout, shlex.split(a.load) if a.load else None)
    text = [s for _, s in lines]
    while text and "ascon v1" not in text[0]:   # what the previous program was still printing
        text.pop(0)
    f = pathlib.Path(a.out) / f"run-{a.board}-{k}.txt"
    f.write_text("\n".join(text) + "\n"); seen.append(text)
    print(f, "done" if done and text else "INCOMPLETE")
print("same in every run" if all(s == seen[0] for s in seen) else "runs differ (see the logs)")
