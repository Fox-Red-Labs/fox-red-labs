"""Shared helpers for tools/dataset: parse the board's lines, read capture files, rates, segments.

Standard library only, so capture.py and check.py run on a stock macOS Python.
"""
import csv
import statistics

NONE = "none"          # label for rows recorded with no class key held


def parse_line(text, nch=None):
    """One line from the board. Returns ('data', [t_ms, v0, v1, ...]), ('header', [names]),
    ('comment', text), or ('bad', text). nch, if known, is the number of values after t_ms."""
    s = text.strip()
    if not s:
        return ("bad", text)
    if s.startswith("#"):
        return ("comment", s)
    parts = s.split(",")
    if parts[0] in ("t_ms", "t") and all(p.isidentifier() for p in parts):
        return ("header", parts)
    try:
        vals = [int(p) for p in parts]
    except ValueError:
        return ("bad", text)
    if len(vals) < 2 or vals[0] < 0 or (nch is not None and len(vals) != nch + 1):
        return ("bad", text)
    return ("data", vals)


def read_capture(path):
    """Read a CSV written by capture.py. Returns (channel_names, rows) where each row is
    (t_ms, [values], label)."""
    with open(path, newline="") as f:
        r = csv.reader(f)
        head = next(r)
        if head[0] != "t_ms" or head[-1] != "label":
            raise ValueError(f"{path}: first column must be t_ms and last must be label, got {head}")
        names = head[1:-1]
        rows = []
        for i, rec in enumerate(r, start=2):
            if len(rec) != len(head):
                raise ValueError(f"{path} line {i}: {len(rec)} fields, expected {len(head)}")
            rows.append((int(rec[0]), [int(v) for v in rec[1:-1]], rec[-1]))
    return names, rows


def rate_stats(t_ms):
    """Sample-rate facts from board timestamps (ms). Returns a dict."""
    out = {"n": len(t_ms), "median_dt_ms": None, "rate_hz": None, "span_s": 0.0,
           "gaps": 0, "missing": 0, "resets": 0, "jitter_ms": None, "gap_list": []}
    if len(t_ms) < 3:
        return out
    dts = [b - a for a, b in zip(t_ms, t_ms[1:])]
    pos = [d for d in dts if d > 0]
    med = statistics.median(pos) if pos else None
    out["median_dt_ms"] = med
    out["resets"] = sum(1 for d in dts if d <= 0)
    if med:
        out["rate_hz"] = 1000.0 / med
        for i, d in enumerate(dts):
            if d > 1.5 * med:
                out["gaps"] += 1
                out["missing"] += round(d / med) - 1
                out["gap_list"].append((t_ms[i], d))
        steady = [abs(d - med) for d in pos if d <= 1.5 * med]
        out["jitter_ms"] = max(steady) if steady else 0.0
    out["span_s"] = sum(d for d in dts if d > 0) / 1000.0
    return out


def segments(rows):
    """Split rows into runs of one label. A run also ends at a time reset (t goes backwards).
    Returns a list of dicts: label, start, end (row indices, end exclusive)."""
    segs = []
    start = 0
    for i in range(1, len(rows) + 1):
        if i == len(rows) or rows[i][2] != rows[start][2] or rows[i][0] <= rows[i - 1][0]:
            segs.append({"label": rows[start][2], "start": start, "end": i})
            start = i
    return segs


def trim(rows, seg, start_s, end_s):
    """Row indices of a segment after dropping start_s seconds at its start and end_s at its end,
    measured on the board's clock."""
    if seg["end"] <= seg["start"]:
        return range(0)
    t0 = rows[seg["start"]][0] + start_s * 1000.0
    t1 = rows[seg["end"] - 1][0] - end_s * 1000.0
    idx = [i for i in range(seg["start"], seg["end"]) if t0 <= rows[i][0] <= t1]
    return range(idx[0], idx[-1] + 1) if idx else range(0)


def count_windows(n_rows, window, stride):
    return 0 if n_rows < window else (n_rows - window) // stride + 1


def split_segments(segs):
    """Assign each labeled segment to train, val or test, by recording order within its class:
    the last segment of a class is test, the one before it val, the rest train. With two segments:
    train and test. With one: train only. Whole segments, so no window crosses splits."""
    by = {}
    for k, s in enumerate(segs):
        if s["label"] != NONE:
            by.setdefault(s["label"], []).append(k)
    split = {}
    for label, ks in by.items():
        for j, k in enumerate(ks):
            if len(ks) >= 3 and j == len(ks) - 1:
                split[k] = "test"
            elif len(ks) >= 3 and j == len(ks) - 2:
                split[k] = "val"
            elif len(ks) == 2 and j == 1:
                split[k] = "test"
            else:
                split[k] = "train"
    return split
