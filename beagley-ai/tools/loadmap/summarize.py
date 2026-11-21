#!/usr/bin/env python3
"""Turn load-map run folders into numbers. Runs on the Mac (or anywhere with Python 3).

  summarize.py RUN_DIR [RUN_DIR ...]      prints a summary of each run and writes RUN_DIR/summary.json

Frame time is the interval between the starts of successive show() calls, over the sampled window only (the first
20 s after the game starts are not in it). Percentiles are nearest-rank.
"""
import collections
import json
import os
import statistics
import sys


def pct(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, max(0, int(round(p / 100.0 * len(v) + 0.5)) - 1))]


def one(d):
    S = [json.loads(l) for l in open(os.path.join(d, "sample.jsonl"))]
    t0, t1 = S[0]["t"], S[-1]["t"]
    dt = t1 - t0
    out = {"run": os.path.basename(d.rstrip("/")), "seconds": round(dt, 1)}
    # frames
    fr = [tuple(map(float, l.split(","))) for l in open(os.path.join(d, "frames.csv")).read().split()[1:]]
    fr = [f for f in fr if t0 <= f[0] <= t1]
    iv = [(b[0] - a[0]) * 1000 for a, b in zip(fr, fr[1:])]
    sh = [(b - a) * 1000 for a, b in fr]
    out["frames"] = len(fr)
    out["fps"] = round(len(iv) / (fr[-1][0] - fr[0][0]), 2)
    out["frame_ms"] = {k: round(v, 2) for k, v in (("mean", statistics.mean(iv)), ("sd", statistics.pstdev(iv)), ("p50", pct(iv, 50)),
                       ("p95", pct(iv, 95)), ("p99", pct(iv, 99)), ("max", max(iv)), ("min", min(iv)))}
    out["frames_over_50ms"] = sum(1 for x in iv if x > 50)
    out["show_ms_mean"] = round(statistics.mean(sh), 2)
    try:
        P = [l.split() for l in open(os.path.join(d, "frames.csv.pose"))]
        P = [(float(a), float(b), float(c)) for a, b, c in P if t0 <= float(a) <= t1]
        out["pose_fps"] = round(statistics.mean(p[1] for p in P), 2)
        out["model_ms"] = round(statistics.mean(p[2] for p in P), 1)
    except (OSError, statistics.StatisticsError):
        pass
    # cores
    c0, c1 = S[0]["cores"], S[-1]["cores"]
    out["core_busy_pct"] = {k: round(100 - 100.0 * (c1[k][1] - c0[k][1]) / (c1[k][0] - c0[k][0]), 1) for k in sorted(c0)}
    out["core_irq_pct"] = {k: round(100.0 * (c1[k][2] - c0[k][2]) / (c1[k][0] - c0[k][0]), 1) for k in sorted(c0)}
    g = [s["gpu"] for s in S if s["gpu"] is not None]
    out["gpu_pct"] = {"mean": round(statistics.mean(g), 1), "max": max(g)} if g else None
    out["temp_c"] = {"start": [round(x / 1000, 1) for x in S[0]["temp"]], "end": [round(x / 1000, 1) for x in S[-1]["temp"]],
                     "max": round(max(max(s["temp"]) for s in S) / 1000, 1)}
    out["fan_pwm"] = sorted(set(s["pwm"] for s in S))
    out["khz"] = sorted(set(s["khz"] for s in S))
    # interrupts a second
    q0, q1 = S[0]["irq"], S[-1]["irq"]
    out["irq_per_s"] = {k: round((sum(q1[k]) - sum(q0.get(k, [0]))) / dt, 1) for k in q1 if sum(q1[k]) - sum(q0.get(k, [0])) > dt / 2}
    # threads of the game: share of one core, and where they ran
    thr = {}
    names = set()
    for s in S:
        names.update(s["thr"])
    for k in names:
        seq = [(s["thr"][k][0], s["thr"][k][1]) for s in S if k in s["thr"]]
        if len(seq) < 2:
            continue
        ticks = seq[-1][0] - seq[0][0]
        share = 100.0 * ticks / 100.0 / dt
        if share < 0.3:
            continue
        where = collections.Counter(c for _, c in seq)
        moves = sum(1 for a, b in zip(seq, seq[1:]) if a[1] != b[1])
        thr[k] = {"pct_of_core": round(share, 1), "core_share": {str(c): round(100.0 * n / len(seq)) for c, n in sorted(where.items())}, "moves": moves}
    out["threads"] = dict(sorted(thr.items(), key=lambda kv: -kv[1]["pct_of_core"]))
    # everything else
    p0, p1 = S[0].get("procs", {}), S[-1].get("procs", {})
    oth = sorted(((100.0 * (p1[k] - p0.get(k, 0)) / 100.0 / dt, k) for k in p1), reverse=True)
    out["procs_pct_of_core"] = {k: round(v, 1) for v, k in oth[:12] if v >= 0.3}
    # C7x and the vision R5F
    try:
        L = collections.defaultdict(list)
        for l in open(os.path.join(d, "c7x.log")):
            p = l.split()
            if len(p) == 3 and p[0][0].isdigit():
                try:
                    L[p[1]].append(float(p[2]))
                except ValueError:
                    pass
        out["remote_core_load_pct"] = {k: {"mean": round(statistics.mean(v), 1), "max": round(max(v), 1)} for k, v in L.items()}
    except OSError:
        pass
    json.dump(out, open(os.path.join(d, "summary.json"), "w"), indent=1)
    return out


for d in sys.argv[1:]:
    o = one(d)
    print("== %s  %.0f s  %d frames  %.2f fps" % (o["run"], o["seconds"], o["frames"], o["fps"]))
    print("   frame ms: " + "  ".join("%s %.1f" % kv for kv in o["frame_ms"].items()) + "  over 50 ms: %d  show %.1f" % (o["frames_over_50ms"], o["show_ms_mean"]))
    print("   pose %s fps  model %s ms  gpu %s  remote %s" % (o.get("pose_fps"), o.get("model_ms"), o["gpu_pct"], o.get("remote_core_load_pct")))
    print("   cores busy %s  irq %s" % (o["core_busy_pct"], o["core_irq_pct"]))
    print("   temp %s  fan %s  khz %s" % (o["temp_c"], o["fan_pwm"], o["khz"]))
    print("   irq/s %s" % o["irq_per_s"])
    for k, v in o["threads"].items():
        print("   thr %-34s %5.1f%%  cores %s  moves %d" % (k, v["pct_of_core"], v["core_share"], v["moves"]))
    print("   procs %s" % o["procs_pct_of_core"])
