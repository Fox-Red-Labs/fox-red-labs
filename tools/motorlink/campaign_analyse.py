#!/usr/bin/env python3
"""Offline analysis of a campaign run saved by campaign.py (raw stream + meta). Our code."""
import gzip, json, struct, sys, pathlib, math, statistics as st
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import link as L, campaign as C


def load(outdir, tag):
    outdir = pathlib.Path(outdir)
    meta = json.loads((outdir / f"{tag}.meta.json").read_text())
    chunks = []
    with gzip.open(outdir / f"{tag}.raw.gz", "rb") as f:
        while True:
            h = f.read(12)
            if len(h) < 12: break
            t, n = struct.unpack("<dI", h); chunks.append((t, f.read(n)))
    vars_ = L.load_vars()
    vs = [vars_[n] for n in meta["names"]]
    raw = C.parse(chunks, vs)
    ser = {}
    for k, v in raw.items():
        short = k.split(".")[-1]
        short = {"value[0]": "Ia", "value[1]": "Ib", "value[2]": "Ic"}.get(short, short)
        ser[short] = v
    return meta, ser


EDGES = ["hallEdgesA", "hallEdgesB", "hallEdgesC"]


def edges_total(ser):
    """cumulative Hall edges (A+B+C) vs time, unwrapping the 16-bit counters. Sampled where all three have a value."""
    out = {}
    for nm in EDGES:
        last = None; acc = 0; pts = []
        for t, v in ser[nm]:
            if last is not None: acc += (v - last) & 0xFFFF
            else: base = v
            last = v; pts.append((t, acc))
        out[nm] = pts
    n = min(len(p) for p in out.values())
    return [(out[EDGES[0]][i][0], sum(out[e][i][1] for e in EDGES)) for i in range(n)]


if __name__ == "__main__":
    meta, ser = load(sys.argv[1], sys.argv[2]); t0 = meta["t0"]
    for nm, x in ser.items(): print(nm, len(x))
    sp = ser["speed_Hz"]
    print("t0", t0, "span", sp[0][0] - t0, sp[-1][0] - t0)
    for s in range(0, int(sp[-1][0] - t0) + 1):
        w = [v for t, v in sp if s <= t - t0 < s + 1]
        e = [v for t, v in ser["state"] if s <= t - t0 < s + 1]
        if w: print(s, round(min(w), 2), round(st.mean(w), 2), round(max(w), 2), "state", set(e))


# ---- the analyses the campaign rows come from ------------------------------------------------------------------
def pct(xs, q):
    xs = sorted(xs); i = q * (len(xs) - 1); lo = int(i); hi = min(lo + 1, len(xs) - 1)
    return xs[lo] + (xs[hi] - xs[lo]) * (i - lo)


def window(x, a, b):
    return [(t, v) for t, v in x if a <= t < b]


def med_filter(x, n=5):
    h = n // 2
    return [(x[i][0], st.median(v for _, v in x[max(0, i - h):i + h + 1])) for i in range(len(x))]


def hall_hz(edges, a, b):
    """mean electrical Hz from the cumulative edge count between the first sample at or after a and the last before b;
    6 edges (3 lines, 2 each) per electrical revolution"""
    pts = [(t, e) for t, e in edges if a <= t < b]
    if len(pts) < 2: return None
    return (pts[-1][1] - pts[0][1]) / 6.0 / (pts[-1][0] - pts[0][0])


def ripple_window(meta, ser, a=13.0, b=18.0):
    t0 = meta["t0"]; A, B = t0 + a, t0 + b
    sp = window(ser["speed_Hz"], A, B)
    v = [x for _, x in sp]; ti_mean = st.mean(v)
    ed = edges_total(ser)
    hz = hall_hz(ed, A, B)
    mean = hz   # TI's estimate has isolated spikes up to hundreds of Hz that wreck its own mean; the Hall mean is the denominator
    lo, hi = pct(v, 0.01), pct(v, 0.99)
    # Hall-only speed over 0.5 s pieces: the coarse cross-check on TI's estimate
    pieces = [hall_hz(ed, A + 0.5 * i, A + 0.5 * (i + 1)) for i in range(int((B - A) / 0.5))]
    out = {"n": len(v), "rate_hz": len(v) / (B - A), "mean_hz": mean, "pp_over_mean_pct": 100 * (max(v) - min(v)) / mean,
           "pp_p1_p99_over_mean_pct": 100 * (hi - lo) / mean, "sd_pct": 100 * st.pstdev(v) / mean,
           "glitches": sum(1 for x in v if abs(x - mean) > 0.5 * mean), "min": min(v), "max": max(v),
           "ti_mean_hz": ti_mean, "ti_median_hz": st.median(v), "pp_p5_p95_over_mean_pct": 100 * (pct(v, 0.95) - pct(v, 0.05)) / mean,
           "hall_mean_hz": hz, "hall_pieces_pp_over_mean_pct": 100 * (max(pieces) - min(pieces)) / hz}
    T = 1.0 / hz
    rip = []; amp = []; sdr = []
    for ph in ("Ia", "Ib", "Ic"):
        s = window(ser[ph], A - T, B)
        rms = []
        j = 0
        for i in range(len(s)):
            if s[i][0] < A: continue
            w = [x for t, x in s if s[i][0] - T < t <= s[i][0]]
            rms.append(math.sqrt(sum(x * x for x in w) / len(w)))
        rip.append(100 * (max(rms) - min(rms)) / st.mean(rms)); amp.append(st.mean(rms) * math.sqrt(2)); sdr.append(100 * st.pstdev(rms) / st.mean(rms))
    out.update({"i_rms_sd_pct": st.median(sdr), "i_ripple_pct_by_phase": rip, "i_ripple_pct": st.median(rip), "i_amp_a_by_phase": amp,
                "i_peak_abs_a": max(abs(x) for ph in ("Ia", "Ib", "Ic") for _, x in window(ser[ph], A, B))})
    return out


def start_time(meta, ser, edges_needed=24):
    t0 = meta["t0"]; ed = edges_total(ser)
    base = None
    for t, e in ed:
        if t < t0: base = e; continue
        if base is None: base = 0
        if e - base >= edges_needed: return t - t0
    return None


def crossing(sp, tw, level, below=True, hold=3):
    """first time after tw where the 5-point median speed is at or beyond the level; needs `hold` samples in a row"""
    f = med_filter([x for x in sp if x[0] >= tw - 0.5])
    run = 0
    for i, (t, v) in enumerate(f):
        if t < tw: continue
        ok = v <= level if below else v >= level
        run = run + 1 if ok else 0
        if run >= hold: return f[i - hold + 1][0] - tw
    return None


def reverse(meta, ser):
    ev = {w: t for t, w in meta["events"]}
    tb, ta = ev["ref_write_before"], ev["ref_write_after"]; tw = tb
    sp = ser["speed_Hz"]; vd = ser["VdcBus_V"]
    pre = [v for t, v in window(vd, tw - 3, tw)]
    post = [(t, v) for t, v in vd if tw <= t < tw + 10]
    pre_sp = [v for t, v in window(sp, tw - 2, tw)]
    return {"write_s": tw - meta["t0"], "write_span_ms": 1000 * (ta - tb), "pre_speed_hz": st.median(pre_sp),
            "t_zero_s": crossing(sp, tw, 0.0), "t_m18_s": crossing(sp, tw, -18.0),
            "t_m20_s": crossing(sp, tw, -19.9),
            "vbus_pre_mean": st.mean(pre), "vbus_pre_max": max(pre), "vbus_pre_min": min(pre),
            "vbus_max": max(v for _, v in post), "vbus_rise": max(v for _, v in post) - st.mean(pre),
            "min_speed_hz": min(v for _, v in med_filter(window(sp, tw, tw + 10))),
            "reached_s": (post[-1][0] - tw) if post else None}


def step(meta, ser, lo=20.0, hi=30.0):
    ev = {w: t for t, w in meta["events"]}; tw = ev["ref_write_before"]
    f = med_filter(window(ser["speed_Hz"], tw - 0.5, tw + 12))
    base = st.median(v for t, v in f if t < tw)
    t10 = next((t - tw for t, v in f if t >= tw and v >= lo + 0.1 * (hi - lo)), None)
    t90 = next((t - tw for t, v in f if t >= tw and v >= lo + 0.9 * (hi - lo)), None)
    peak = max(v for t, v in f if t >= tw)
    band = 0.02 * hi
    last_out = None
    for t, v in f:
        if t >= tw and abs(v - hi) > band: last_out = t - tw
    end = f[-1][0] - tw
    return {"base_hz": base, "t10_s": t10, "t90_s": t90, "rise_s": (t90 - t10) if t10 is not None and t90 is not None else None,
            "peak_hz": peak, "overshoot_pct": 100 * (peak - hi) / (hi - lo), "last_outside_2pct_s": last_out, "window_s": end}


def hall_bins(ser, a, b, w):
    ed = edges_total(ser); out = []
    t = a
    while t + w <= b + 1e-9:
        h = hall_hz(ed, t, t + w)
        out.append((t + w / 2, h)); t += w
    return out


def step_hall(meta, ser, lo=20.0, hi=30.0, w=0.25):
    """step metrics from the Hall edge rate in 0.25 s bins (direction unknown, magnitude only): TI's own speed_Hz is
    too spiky to cross-threshold. Edge quantisation at 30 Hz electrical is 6 edges per revolution: about 0.5 Hz in 0.25 s."""
    tw = {w_: t for t, w_ in meta["events"]}["ref_write_before"]
    bins = [(t - tw, h) for t, h in hall_bins(ser, tw, tw + 12, w) if h is not None]
    t10 = next((t for t, h in bins if h >= lo + 0.1 * (hi - lo)), None)
    t90 = next((t for t, h in bins if h >= lo + 0.9 * (hi - lo)), None)
    peak = max(h for _, h in bins)
    band = 0.02 * hi
    out_of = [t for t, h in bins if abs(h - hi) > band]
    return {"t10_s": t10, "t90_s": t90, "rise_s": (t90 - t10) if t10 is not None and t90 is not None else None,
            "peak_hz": peak, "overshoot_pct": max(0.0, 100 * (peak - hi) / (hi - lo)), "min_after_rise_hz": min(h for t, h in bins if t > (t90 or 0)),
            "last_outside_2pct_s": out_of[-1] if out_of else None, "bins": len(bins)}


def reverse_hall(meta, ser, w=0.05, span=3.0):
    """Hall edge rate (magnitude only) after the reference write, to see whether the rotor slowed before the fault"""
    tw = {w_: t for t, w_ in meta["events"]}["ref_write_before"]
    return [(round(t - tw, 3), None if h is None else round(h, 1)) for t, h in hall_bins(ser, tw - 0.2, tw + span, w)]
