#!/usr/bin/env python3
"""Summarize the runs of host/board_session.sh: board_summary.py <board out folder> <Mac runs folder> <log folder>
Writes board-m33-<model>-perf.txt and board-m33-<model>-acc.txt. The accuracy file compares every m-results line with the Mac build's line for the
same input, in order. A line counts as equal only when its text and its input file name are equal.  SPDX-License-Identifier: BSD-3-Clause"""
import glob, re, sys
from pathlib import Path
board, mac, out = (Path(a) for a in sys.argv[1:4])

def lines(folder):
    """[(input name with segment, m-results text)] from a runner log"""
    got, name = [], ""
    for ln in open(glob.glob(str(folder / "sessions/*/log.txt"))[0], errors="replace"):
        m = re.search(r"Loading file (\S+) segment (\d+)", ln)
        if m: name = m.group(1) + ":" + m.group(2)
        m = re.search(r"m-results\s*:\s*(\[.*\])", ln)
        if m: got.append((name, m.group(1)))
    return got

for model in ("kws", "ic", "ad", "vww"):
    perf = sorted(board.glob(f"{model}-p-[0-9]"))
    if not perf: continue
    with open(out / f"board-m33-{model}-perf.txt", "w") as f:
        print(f"MLPerf Tiny runner, performance mode, {model}, LP-MSPM33C321A at 160 MHz. Result not verified by MLCommons Association.", file=f)
        for p in perf:
            t = open(f"{p}.out", errors="replace").read()
            rows = re.findall(r"# Inferences : (\d+)\nRuntime: ([\d.]+) sec\.\nThroughput: ([\d.]+)", t)
            med = re.search(r"Median throughput is\s+([\d.]+)", t).group(1)
            err = re.search(r'"errors": (\[.*?\])', t).group(1)
            print(f"run {p.name[-1]}: median {med} inf./s = {1000 / float(med):.2f} ms, runner errors {err}", file=f)
            for n, (i, r, th) in enumerate(rows, 1): print(f"  window {n}: {i} inferences in {r} s, {float(th):.3f} inf./s", file=f)
    ref = lines(mac / f"{model}-a-r2")
    with open(out / f"board-m33-{model}-acc.txt", "w") as f:
        print(f"MLPerf Tiny runner, accuracy mode, {model}, LP-MSPM33C321A. Result not verified by MLCommons Association.", file=f)
        for p in sorted(board.glob(f"{model}-a-[0-9]")):
            t = open(f"{p}.out", errors="replace").read(); got = lines(p)
            same = sum(a == b for a, b in zip(got, ref))
            files = len({a.split(":")[0] for a, _ in got})
            top = re.search(r"Top 1% = ([\d.]+)", t).group(1); err = re.search(r'"errors": (\[.*?\])', t).group(1)
            print(f"run {p.name[-1]}: {files} input files, {len(got)} result lines, {same} equal to the Mac build's line for the same input, "
                  f"top 1 {top} percent, runner errors {err}", file=f)
            if "Only one class is present" in t: print("  runner warning: Only one class is present in y_true. ROC AUC score is not defined in that case.", file=f)
