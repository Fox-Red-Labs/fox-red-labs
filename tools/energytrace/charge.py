#!/usr/bin/env python3
"""Charge and energy from a current capture, per window and per successful event. No probe needed: it reads a CSV.

  python3 tools/energytrace/charge.py CAPTURE.csv --volts 3.3
  python3 tools/energytrace/charge.py CAPTURE.csv --volts 3.3 --window 1000 61000
  python3 tools/energytrace/charge.py CAPTURE.csv --volts 3.3 --window 1000 61000 --successes 58 --attempts 60 --baseline-ma 0.010
  python3 tools/energytrace/charge.py --budget --capacity-mah 600 --years 3 --sleep-ua 10 --period-s 60

Input: the CSV etcap.py writes (t_ms,ticks,current_mA), or any CSV with t_ms and current_mA and, when the supply was measured,
voltage_V. Samples are equal-width bins counted from the start of the capture; a capture with a gap or uneven steps is refused,
because a sum over it would be wrong without saying so.

What it reports, and what it does not:
  charge_uC   sum of current x bin width (mA x ms = uC) over the window. Every load on the measured rail is in it.
  energy_uJ   sum of current x voltage x bin width. With --volts the voltage is the nominal you typed, not a measurement.
  per success total charge in the window divided by the readings that succeeded. A failed attempt still costs charge, so it
              stays in the total. No successes: the run failed and there is no ratio.
  above baseline   charge minus baseline current x window length, shown beside the total and never in place of it. The baseline
              is a number you supply from a separate capture; this tool does not guess it from the same trace.
A bin is the finest thing it can see: etcap.py's standard stream has 0.5 ms bins and the HDR stream's CSV has 1 ms averages, so an
event shorter than a bin cannot be placed or sized from these files.
"""
import argparse
import csv
import json
import math
import statistics
import sys


class CaptureError(ValueError):
    pass


def load(path, volts=None):
    """Read a capture. Returns (bin_ms, [(current_mA, voltage_V)])."""
    with open(path, encoding="utf-8-sig", newline="") as f:
        rd = csv.DictReader(f)
        cols = rd.fieldnames or []
        if "t_ms" not in cols or "current_mA" not in cols:
            raise CaptureError(f"{path}: needs columns t_ms and current_mA, has {cols}")
        has_v = "voltage_V" in cols
        if has_v and volts is not None:
            raise CaptureError("the capture has a voltage_V column; do not pass --volts as well")
        if not has_v and volts is None:
            raise CaptureError("no voltage_V column; pass --volts with the supply voltage")
        t, rows = [], []
        for r in rd:
            t.append(float(r["t_ms"]))
            rows.append((float(r["current_mA"]), float(r["voltage_V"]) if has_v else float(volts)))
    if len(rows) < 2:
        raise CaptureError("needs at least two samples")
    if not all(math.isfinite(x) for x in t) or not all(math.isfinite(i) and math.isfinite(v) and v > 0 for i, v in rows):
        raise CaptureError("a sample is not a number, or a voltage is zero or negative")
    steps = [b - a for a, b in zip(t, t[1:])]
    bin_ms = statistics.median(steps)
    if bin_ms <= 0 or any(abs(s - bin_ms) > 0.01 * bin_ms for s in steps):
        raise CaptureError("uneven time steps or a gap; split the capture and check each part")
    return bin_ms, rows


def integrate(bin_ms, rows, window=None):
    """Charge and energy over [start, end) in ms from the start of the capture. A bin cut by the window counts for the part inside."""
    total_ms = len(rows) * bin_ms
    start, end = window if window else (0.0, total_ms)
    if not (0 <= start < end <= total_ms + 1e-9):
        raise CaptureError(f"window {start} to {end} ms is outside the capture (0 to {total_ms} ms)")
    q = e = 0.0
    first, last = int(start // bin_ms), min(len(rows), int(math.ceil(end / bin_ms)))
    for k in range(first, last):
        w = min(end, (k + 1) * bin_ms) - max(start, k * bin_ms)
        if w > 0:
            i, v = rows[k]
            q += w * i
            e += w * i * v
    return {"bin_ms": bin_ms, "start_ms": start, "end_ms": end, "charge_uC": q, "energy_uJ": e, "mean_mA": q / (end - start)}


def per_success(result, successes, attempts=None, baseline_ma=None):
    """Add the per-reading figures to an integrate() result."""
    out = dict(result)
    if attempts is not None and successes > attempts:
        raise CaptureError("more successes than attempts")
    out["successes"], out["attempts"] = successes, attempts
    out["failed"] = None if attempts is None else attempts - successes
    out["charge_per_success_uC"] = result["charge_uC"] / successes if successes else None
    out["energy_per_success_uJ"] = result["energy_uJ"] / successes if successes else None
    out["verdict"] = "ok" if successes else "failed run: no successful reading, no ratio"
    if baseline_ma is not None:
        above = result["charge_uC"] - baseline_ma * (result["end_ms"] - result["start_ms"])
        out["baseline_mA"] = baseline_ma
        out["charge_above_baseline_uC"] = above
        out["charge_above_baseline_per_success_uC"] = above / successes if successes else None
    return out


def budget(capacity_mah, years, sleep_ua, period_s):
    """Average current a battery allows, and the charge left for each period after sleep. capacity_mah is the usable capacity
    at the battery terminals after every reserve; this is a budget check, not a lifetime estimate."""
    hours = years * 365 * 24
    avg_ua = capacity_mah * 1000.0 / hours
    left_ua = avg_ua - sleep_ua
    return {"hours": hours, "average_uA_allowed": avg_ua, "after_sleep_uA": left_ua,
            "charge_per_period_uC": left_ua * period_s if left_ua > 0 else 0.0,
            "verdict": "ok" if left_ua > 0 else "sleep current alone uses the whole budget"}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("file", nargs="?")
    ap.add_argument("--volts", type=float)
    ap.add_argument("--window", nargs=2, type=float, metavar=("START_MS", "END_MS"))
    ap.add_argument("--successes", type=int)
    ap.add_argument("--attempts", type=int)
    ap.add_argument("--baseline-ma", type=float)
    ap.add_argument("--budget", action="store_true")
    ap.add_argument("--capacity-mah", type=float)
    ap.add_argument("--years", type=float)
    ap.add_argument("--sleep-ua", type=float, default=0.0)
    ap.add_argument("--period-s", type=float, default=60.0)
    a = ap.parse_args(argv)
    try:
        if a.budget:
            if a.capacity_mah is None or a.years is None:
                ap.error("--budget needs --capacity-mah and --years")
            out = budget(a.capacity_mah, a.years, a.sleep_ua, a.period_s)
        else:
            if not a.file:
                ap.error("give a capture file, or --budget")
            bin_ms, rows = load(a.file, a.volts)
            out = integrate(bin_ms, rows, tuple(a.window) if a.window else None)
            out["file"], out["voltage"] = a.file, "column" if a.volts is None else f"nominal {a.volts} V"
            if a.successes is not None:
                out = per_success(out, a.successes, a.attempts, a.baseline_ma)
    except CaptureError as e:
        print(f"refused: {e}", file=sys.stderr)
        return 2
    print(json.dumps(out, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
