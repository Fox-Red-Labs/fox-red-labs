#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Do the ESPHome component's parser and radar_live.py read the same frames and tracks from the same bytes?

  compare_live.py capture.bin [capture.bin ...]     raw bytes from the radar
  compare_live.py --saved <runs folder>             the lab's saved decoded runs, written back to bytes (frames.py)

Prints, per input, frames from each reader, frames that match (number, target count, ids, x y z vx vy to 3
decimals), frames that differ, and how many tracked targets were compared. --saved checks the handling of
tracks, not their byte layout: the bytes come from the layout both readers use."""
import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
LIVE = os.path.abspath(os.path.join(HERE, "../../../iwrl6432boost/live"))
sys.path.insert(0, LIVE)
import radar_live as rl
from frames import encode, saved_runs


def build(out):
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++11", "-O1", os.path.join(HERE, "dump_frames.cpp"),
                    "-o", out], check=True)


def compare(exe, path):
    data = open(path, "rb").read()
    want = {}
    frames = rl.split_frames(data)[0]
    for fr in frames:
        d = rl.decode(fr)
        tr = sorted(d["tracks"], key=lambda t: t["id"])
        line = "%d,%d" % (d["frame"], len(tr)) + "".join(
            ",%d,%.3f,%.3f,%.3f,%.3f,%.3f" % (t["id"], t["x"], t["y"], t["z"], t["vx"], t["vy"]) for t in tr[:8])
        want[d["frame"]] = line
    p = subprocess.run([exe, path], capture_output=True, text=True, check=True)
    got = {int(l.split(",")[0]): l for l in p.stdout.splitlines()}
    same = sum(1 for k in want if got.get(k) == want[k])
    return {"radar_live": len(want), "component": len(got), "match": same,
            "differ": sum(1 for k in want if k in got and got[k] != want[k]),
            "only_radar_live": len(set(want) - set(got)), "only_component": len(set(got) - set(want)),
            "targets": sum(int(l.split(",")[1]) for l in want.values()), "parser": p.stderr.strip()}


def main(argv):
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "dump_frames")
        build(exe)
        inputs = []
        if argv[:1] == ["--saved"]:
            for name, frames in saved_runs(argv[1]):
                path = os.path.join(tmp, name + ".bin")
                open(path, "wb").write(b"".join(encode(f) for f in frames))
                inputs.append((name, path))
        else:
            inputs = [(os.path.basename(p), p) for p in argv]
        if not inputs:
            sys.exit(__doc__)
        bad = 0
        total = {}
        for name, path in inputs:
            r = compare(exe, path)
            bad += r["differ"] + r["only_radar_live"] + r["only_component"]
            print(name, " ".join(f"{k}={v}" for k, v in r.items()))
            for k, v in r.items():
                if k != "parser":
                    total[k] = total.get(k, 0) + v
        print("TOTAL", " ".join(f"{k}={v}" for k, v in total.items()))
        return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
