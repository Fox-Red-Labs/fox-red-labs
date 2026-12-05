#!/usr/bin/env python3
"""Check recorded sensor data before training on it: sample rate, gaps, class balance, enough
windows, a per-class summary, and an optional plot. Optionally write the data in TI's dataset
layout for Edge AI Studio or tinyml-tensorlab.

  python3 check.py shake-1.csv shake-2.csv shake-3.csv
  python3 check.py shake-*.csv --plot shake.png
  python3 check.py shake-*.csv --export-ti dataset/

Each file is one recording session. Inside a file, every run of one label is a segment. The
first --trim-start seconds and last --trim-end seconds of each segment are dropped (the moments
around a key press). Rows labeled "none" are ignored.

Exit code 0 when every check passes, 1 when any check prints WARN (the report says which).
Standard library only; the plot needs matplotlib (pip install matplotlib==3.11.2).
"""
import argparse
import os
import statistics
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dslib  # noqa: E402


def load(paths, trim_start, trim_end):
    """Returns names, a list of segments (dicts with label, file, rows, idx, split), per-file stats."""
    names = None
    segs = []
    files = []
    for p in paths:
        n, rows = dslib.read_capture(p)
        if names is None:
            names = n
        elif n != names:
            raise SystemExit(f"{p}: columns {n} differ from {names} in the first file")
        st = dslib.rate_stats([r[0] for r in rows])
        files.append((p, len(rows), st))
        for s in dslib.segments(rows):
            keep = dslib.trim(rows, s, trim_start, trim_end)
            segs.append({"label": s["label"], "file": p, "rows": rows, "keep": keep,
                         "raw": s["end"] - s["start"]})
    split = dslib.split_segments(segs)
    for k, s in enumerate(segs):
        s["split"] = split.get(k, "-")
    return names, segs, files


def report(names, segs, files, window, stride, min_windows, min_segments, rate_tol):
    warn = []
    out = []
    rates = []
    out.append("Files")
    for p, n, st in files:
        if not st["rate_hz"]:
            out.append(f"  {p}: {n} rows, too few to measure")
            warn.append(f"{p}: fewer than 3 rows")
            continue
        rates.append(st["rate_hz"])
        out.append(f"  {p}: {n} rows, {st['span_s']:.1f} s, {st['rate_hz']:.2f} Hz (median step {st['median_dt_ms']:g} ms, "
                   f"largest step off the median {st['jitter_ms']:g} ms), gaps {st['gaps']} ({st['missing']} samples missing), "
                   f"time resets {st['resets']}")
        lost = st["missing"] / max(1, n + st["missing"])
        if lost > 0.01:
            warn.append(f"{p}: {100 * lost:.1f}% of samples missing (more than 1%)")
        for t, d in st["gap_list"][:3]:
            out.append(f"      gap of {d} ms after t_ms {t}")
        if st["resets"]:
            warn.append(f"{p}: the board's clock went backwards {st['resets']} time(s): did the board reset mid-recording?")
    if rates and (max(rates) - min(rates)) > rate_tol * statistics.median(rates):
        warn.append(f"sample rates differ between files: {min(rates):.2f} to {max(rates):.2f} Hz")

    labels = sorted({s["label"] for s in segs if s["label"] != dslib.NONE})
    out.append("")
    out.append(f"Classes (window {window} samples, stride {stride}; segments trimmed)")
    out.append(f"  {'class':<12} {'rows':>7} {'kept':>7} {'seconds':>8} {'segments':>8} {'windows':>8}  train/val/test windows")
    wins = {}
    for c in labels:
        cs = [s for s in segs if s["label"] == c]
        raw = sum(s["raw"] for s in cs)
        kept = sum(len(s["keep"]) for s in cs)
        w = {sp: sum(dslib.count_windows(len(s["keep"]), window, stride) for s in cs if s["split"] == sp)
             for sp in ("train", "val", "test")}
        wins[c] = sum(w.values())
        rate = statistics.median(rates) if rates else 1
        out.append(f"  {c:<12} {raw:>7} {kept:>7} {kept / rate:>8.1f} {len(cs):>8} {wins[c]:>8}  {w['train']}/{w['val']}/{w['test']}")
        if wins[c] < min_windows:
            warn.append(f"class {c}: {wins[c]} windows, fewer than {min_windows}: record more")
        if len(cs) < min_segments:
            warn.append(f"class {c}: {len(cs)} segment(s), fewer than {min_segments}: record it in separate sessions "
                        f"so a whole session can be held out for testing")
    none_rows = sum(s["raw"] for s in segs if s["label"] == dslib.NONE)
    out.append(f"  ({none_rows} rows labeled none, ignored)")
    if len(labels) < 2:
        warn.append(f"{len(labels)} class(es) found; a classifier needs at least 2")
    elif min(wins.values()) > 0:
        ratio = max(wins.values()) / min(wins.values())
        out.append(f"  balance: largest class has {ratio:.2f} times the windows of the smallest")
        if ratio > 1.5:
            warn.append(f"classes unbalanced: {ratio:.2f} to 1 (aim for 1.5 or less): record more of the small class")

    out.append("")
    out.append("Per class, per channel: mean, standard deviation, min, max (raw counts)")
    clip = 0
    for c in labels:
        out.append(f"  {c}")
        vals = [s["rows"][i][1] for s in segs if s["label"] == c for i in s["keep"]]
        for j, nm in enumerate(names):
            col = [v[j] for v in vals]
            if not col:
                continue
            clip += sum(1 for x in col if x <= -32768 or x >= 32767)
            sd = statistics.pstdev(col) if len(col) > 1 else 0.0
            out.append(f"    {nm:<6} {statistics.fmean(col):>9.1f} {sd:>9.1f} {min(col):>7} {max(col):>7}")
    if clip:
        warn.append(f"{clip} values at the sensor's limit (-32768 or 32767): the range is too small for this motion")
    return out, warn


def export_ti(names, segs, outdir):
    """TI's classification layout: classes/<label>/*.csv and annotations/instances_*_list.txt.
    Columns: time_ms (TI drops any column whose name contains 'time') then the channels."""
    lists = {"train": [], "val": [], "test": []}
    counter = {}
    for s in segs:
        if s["label"] == dslib.NONE or not len(s["keep"]):
            continue
        d = os.path.join(outdir, "classes", s["label"])
        os.makedirs(d, exist_ok=True)
        counter[s["label"]] = counter.get(s["label"], 0) + 1
        stem = os.path.splitext(os.path.basename(s["file"]))[0]
        fn = f"{stem}_seg{counter[s['label']]}.csv"
        with open(os.path.join(d, fn), "w") as f:
            f.write(",".join(["time_ms"] + names) + "\n")
            for i in s["keep"]:
                t, v, _ = s["rows"][i]
                f.write(",".join(str(x) for x in [t] + v) + "\n")
        lists.get(s["split"], lists["train"]).append(f"{s['label']}/{fn}")
    ad = os.path.join(outdir, "annotations")
    os.makedirs(ad, exist_ok=True)
    allf = []
    for sp, items in lists.items():
        with open(os.path.join(ad, f"instances_{sp}_list.txt"), "w") as f:
            f.write("".join(x + "\n" for x in items))
        allf += items
    with open(os.path.join(ad, "file_list.txt"), "w") as f:
        f.write("".join(x + "\n" for x in sorted(allf)))
    return {sp: len(v) for sp, v in lists.items()}


def plot(names, segs, path, seconds=5.0):
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except ImportError:
        print("plot skipped: matplotlib is not installed (pip install matplotlib==3.11.2)")
        return False
    labels = sorted({s["label"] for s in segs if s["label"] != dslib.NONE})
    fig, axes = plt.subplots(len(labels), 1, figsize=(10, 2.4 * len(labels)), sharex=True, squeeze=False)
    for ax, c in zip(axes[:, 0], labels):
        s = next(s for s in segs if s["label"] == c and len(s["keep"]))
        rows = [s["rows"][i] for i in s["keep"]]
        t0 = rows[0][0]
        rows = [r for r in rows if r[0] - t0 <= seconds * 1000]
        t = [(r[0] - t0) / 1000 for r in rows]
        for j, nm in enumerate(names):
            ax.plot(t, [r[1][j] for r in rows], label=nm, linewidth=0.8)
        ax.set_title(f"{c}: {t[-1]:.1f} s from {os.path.basename(s['file'])} (first segment, trimmed)", fontsize=9, loc="left")
        ax.set_ylabel("raw counts")
    axes[-1, 0].set_xlabel("seconds")
    axes[0, 0].legend(ncol=len(names), fontsize=8, loc="upper right")
    fig.tight_layout()
    fig.savefig(path, dpi=110)
    print(f"plot written to {path}")
    return True


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("files", nargs="+")
    ap.add_argument("--window", type=int, default=128, help="samples per training window (default 128)")
    ap.add_argument("--stride", type=int, default=32, help="samples between window starts (default 32)")
    ap.add_argument("--trim-start", type=float, default=1.0, help="seconds dropped at the start of each segment")
    ap.add_argument("--trim-end", type=float, default=0.5, help="seconds dropped at the end of each segment")
    ap.add_argument("--min-windows", type=int, default=100, help="warn below this many windows per class")
    ap.add_argument("--min-segments", type=int, default=3, help="warn below this many segments per class")
    ap.add_argument("--rate-tolerance", type=float, default=0.02, help="allowed rate spread between files, as a fraction")
    ap.add_argument("--plot", help="write a PNG of the first seconds of each class (needs matplotlib)")
    ap.add_argument("--export-ti", metavar="DIR", help="write TI's classes/ and annotations/ layout here")
    args = ap.parse_args(argv)
    names, segs, files = load(args.files, args.trim_start, args.trim_end)
    out, warn = report(names, segs, files, args.window, args.stride, args.min_windows, args.min_segments,
                       args.rate_tolerance)
    print("\n".join(out))
    if args.plot:
        plot(names, segs, args.plot)
    if args.export_ti:
        n = export_ti(names, segs, args.export_ti)
        print(f"TI layout written to {args.export_ti}: {n['train']} train, {n['val']} val, {n['test']} test files")
    print("")
    for w in warn:
        print("WARN " + w)
    print("OK: every check passed" if not warn else f"{len(warn)} warning(s)")
    return 1 if warn else 0


if __name__ == "__main__":
    sys.exit(main())
