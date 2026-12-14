#!/usr/bin/env python3
"""Replay the drop gate on a recorded analog-accelerometer stream (capture/main_analog.c) or on a CSV of samples.
The gate is a line-for-line port of capture/dd_gate_samples.c (free fall = every axis inside +-400 mg for 3 samples; impact stand-in = any axis beyond 1800 mg
after the zero-g offsets from the first 100 samples, stack flat, Z up) driving a port of core/dd_core.c (dd_on_freefall, dd_on_impact, dd_poll, deliver).
test_replay_gate.py checks that this port and the C code print the same events on the same trace.

  replay_gate.py LOG.bin --out DIR [--height-in 10.0]     LOG.bin = raw serial bytes from capture_real.py
Writes DIR/<name>-samples.csv (t_s, raw mg, corrected g, magnitude), DIR/<name>-events.json, and one PNG per low-g candidate (time, X Y Z, magnitude,
the gate's free-fall arm and impact marks) plus <name>-overview.png.  Conversion: counts to mg is (c - 2048) x 625 / 512 on the board (819.2 counts per g,
660 mV/g at 3.3 V, ratiometric: KXTC9-2050 data sheet Rev. 2 Table 1), the zero-g offsets come from the rest reading, and the sensor is +-2 g so impacts saturate."""
import argparse, csv, json, math, os, re, struct, sys

MAX_EV = 16
G_MM_S2, FF_MG, FF_N, IMPACT_MG, CAL_N, HOLDOFF_MS = 9807, 400, 3, 1800, 100, 200
FF_MIN_PCT, FF_WAIT_MS, REPORT_MS = 90, 1200, 2000
STANDBY, ARMED, REPORT = 0, 1, 2
CLS = {0: "none", 1: "drop", 2: "tip-over", 3: "hit"}


def crc16(b):
    c = 0xFFFF
    for x in b:
        c ^= x << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def isqrt(v):
    return math.isqrt(v)


def fall_time_ms(h10):          # dd_fall_time_ms
    return isqrt((2 * h10 * 254 * 1000000) // (100 * G_MM_S2))


def min_ff_ms(h10):             # dd_min_freefall_ms
    return fall_time_ms(h10) * FF_MIN_PCT // 100


class Core:
    """Port of the parts of core/dd_core.c that decide drop or hit."""
    def __init__(self, h10):
        h10 = h10 if 80 <= h10 <= 120 else 100         # dd_init: a height outside 8.0 to 12.0 in becomes the 10 in default
        self.h10, self.state, self.ff_start, self.report_start = h10, STANDBY, 0, 0
        self.q, self.pending, self.rep_armed, self.rep_ff = [], None, False, 0
        self.lost = 0; self.arms = []

    def _deliver(self, e, t):
        if self.state == REPORT:
            if self.pending is None:
                self.pending = e
            else:
                self.lost += 1
            return
        self.q.append(e); self.state = REPORT; self.report_start = t

    def on_freefall(self, t):
        if self.state == STANDBY:
            self.state, self.ff_start = ARMED, t; self.arms.append(t)
        elif self.state == REPORT:
            self.rep_armed, self.rep_ff = True, t

    def on_impact(self, t, peak):
        ff, cls = 0, 3
        if self.state == ARMED:
            ff = (t - self.ff_start) & 0xFFFFFFFF      # unsigned 32 bit timer like C
            if ff >= min_ff_ms(self.h10):
                cls = 1
            self.state = STANDBY
        elif self.state == REPORT and self.rep_armed:
            ff = (t - self.rep_ff) & 0xFFFFFFFF; self.rep_armed = False
            if ff >= min_ff_ms(self.h10):
                cls = 1
        self._deliver(dict(cls=cls, freefall_ms=min(ff, 32767), peak_g=min(peak, 400)), t)

    def poll(self, t):
        if self.state == ARMED and ((t - self.ff_start) & 0xFFFFFFFF) > FF_WAIT_MS:
            self.state = STANDBY
        if self.rep_armed and ((t - self.rep_ff) & 0xFFFFFFFF) > FF_WAIT_MS:
            self.rep_armed = False
        if self.state == REPORT and ((t - self.report_start) & 0xFFFFFFFF) >= REPORT_MS:
            self.state = STANDBY
            if self.pending is not None:
                self.q.append(self.pending); self.pending = None; self.state = REPORT; self.report_start = t
            elif self.rep_armed:
                self.state, self.ff_start, self.rep_armed = ARMED, self.rep_ff, False
                self.arms.append(self.ff_start)


class Gate:
    """Port of capture/dd_gate_samples.c."""
    def __init__(self, h10=100):
        self.core = Core(h10); self.sum = [0, 0, 0]; self.n = 0; self.off = None; self.ff_run = 0; self.last_impact = 0
        self.events = []; self.rest_mean = None; self.rest_mag = None; self.ff_runs = []; self._run_start = None

    @staticmethod
    def _rdiv(s, n):            # C integer division truncates toward zero
        v = s + n // 2 if s >= 0 else s - n // 2
        return int(v / n) if abs(v) < 2 ** 52 else v // n

    def sample(self, t, v):
        if self.off is None:
            for k in range(3):
                self.sum[k] += v[k]
            self.n += 1
            if self.n == CAL_N:
                self.rest_mean = [self._rdiv(s, CAL_N) for s in self.sum]
                self.off = list(self.rest_mean); self.off[2] -= 1000
                self.rest_mag = isqrt(sum(m * m for m in self.rest_mean))
            return
        a = [v[k] - self.off[k] for k in range(3)]
        mx = max(abs(x) for x in a)
        if all(abs(x) < FF_MG for x in a):
            self.ff_run += 1
            if self.ff_run == 1:
                self._run_start = t
            if self.ff_run == FF_N:
                self.core.on_freefall(t)
        else:
            if self.ff_run >= FF_N:
                self.ff_runs.append((self._run_start, t))
            self.ff_run = 0
        if mx >= IMPACT_MG and (self.last_impact == 0 or t - self.last_impact >= HOLDOFF_MS):
            self.last_impact = t or 1
            self.core.on_impact(t, (mx + 999) // 1000)
        self.core.poll(t)
        while self.core.q:
            e = self.core.q.pop(0); e["t_ms"] = t
            if len(self.events) < MAX_EV:             # the C gate keeps DDG_MAX_EV events and drops the rest
                self.events.append(e)


def run_gate(rows, h10=100):
    g = Gate(h10)
    for t, x, y, z in rows:
        g.sample(t, (x, y, z))
    return g


def parse_log(b):
    """(header, rows [(t_ms, x, y, z) in mg], fd_lines, end, bad) from raw serial bytes; frames are CRC-checked, A5 5A is searched in the buffer."""
    hdr, rows, end, ev, bad, i, nseq = None, [], None, None, 0, 0, 0
    gaps = []
    while True:
        k = b.find(b"\xa5\x5a", i)
        if k < 0 or k + 5 > len(b):
            break
        t, n = b[k + 2], b[k + 3] | b[k + 4] << 8
        if k + 7 + n > len(b) or n > 250:
            i = k + 1; bad += 1; continue
        if crc16(b[k + 2:k + 5 + n]) != (b[k + 5 + n] | b[k + 6 + n] << 8):
            i = k + 1; bad += 1; continue
        pl = b[k + 5:k + 5 + n]
        want = {1: 26, 4: 9, 5: 12}.get(t)
        if (want is not None and n != want) or (t == 3 and not (16 <= n <= 250 and (n - 10) % 6 == 0)) or t not in (1, 3, 4, 5):
            i = k + 1; bad += 1; continue                  # CRC-valid but the wrong size for its type: not a frame
        i = k + 7 + n
        if t == 1:
            f = struct.unpack("<BIBHHHHHHHHI", pl); hdr = dict(record=f[1], kind=f[2], odr=f[5], range_g=f[7], fw=f[11])
        elif t == 3:
            seq, t0, cnt, fl = struct.unpack("<IIBB", pl[:10])
            if cnt * 6 + 10 != n:
                bad += 1; continue
            if seq != nseq:
                gaps.append((nseq, seq))
            nseq = seq + 1
            for s in range(cnt):
                x, y, z = struct.unpack("<hhh", pl[10 + 6 * s:16 + 6 * s]); rows.append((t0 // 1000 + 10 * s, x, y, z))
        elif t == 4:
            ms, said, ff, pk = struct.unpack("<IBHH", pl); ev = dict(t_ms=ms, said=said, freefall_ms=ff, peak_g_x10=pk)
        elif t == 5:
            end = struct.unpack("<III", pl)
    fd = []
    for m in re.finditer(rb"\$(FD,[^\n*]*)\*([0-9A-F]{2})", b):
        x = 0
        for c in m.group(1):
            x ^= c
        fd.append((m.group(0).decode(), x == int(m.group(2), 16)))
    parse_log.gaps = gaps                               # (expected seq, got seq) pairs: a missing frame
    return hdr, rows, fd, ev, end, bad


def candidates(rows, off):
    """Low-g stretches: every axis inside +-400 mg of its rest-corrected value for at least 3 samples, for plotting even when the gate did not fire."""
    out, start = [], None
    for idx, (t, x, y, z) in enumerate(rows):
        a = (x - off[0], y - off[1], z - off[2]); low = all(abs(v) < FF_MG for v in a)
        if low and start is None:
            start = idx
        if not low and start is not None:
            if idx - start >= 3:
                out.append((start, idx))
            start = None
    if start is not None and len(rows) - start >= 3:
        out.append((start, len(rows)))
    return out


def plot(rows, off, g, lo, hi, path, title):
    import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
    ts = [r[0] / 1000 for r in rows[lo:hi]]
    ax_ = [[(r[k + 1] - off[k]) / 1000 for r in rows[lo:hi]] for k in range(3)]
    mag = [math.sqrt(sum(((r[k + 1] - off[k]) / 1000) ** 2 for k in range(3))) for r in rows[lo:hi]]
    fig, ax = plt.subplots(figsize=(9, 4.6), dpi=110)
    for d, n, c in zip(ax_, "XYZ", ("#1f77b4", "#2ca02c", "#d62728")):
        ax.plot(ts, d, "-o", ms=2.5, lw=1, label=n, color=c)
    ax.plot(ts, mag, "-", lw=1.8, color="k", label="magnitude")
    ax.axhspan(-FF_MG / 1000, FF_MG / 1000, color="#999", alpha=0.12, label="free-fall band +-0.4 g")
    ax.axhline(IMPACT_MG / 1000, color="#c60", ls=":", lw=1); ax.axhline(-IMPACT_MG / 1000, color="#c60", ls=":", lw=1)
    t_lo, t_hi = ts[0], ts[-1]
    for ta in g.core.arms:
        if t_lo <= ta / 1000 <= t_hi:
            ax.axvline(ta / 1000, color="#2ca02c", ls="--"); ax.text(ta / 1000, 2.55, "free-fall armed", rotation=90, va="top", ha="right", fontsize=7)
    for e in g.events:
        if t_lo <= e["t_ms"] / 1000 <= t_hi:
            ax.axvline(e["t_ms"] / 1000, color="#d62728", ls="--")
            ax.text(e["t_ms"] / 1000, 2.55, "gate: %s, ff %d ms" % (CLS[e["cls"]], e["freefall_ms"]), rotation=90, va="top", ha="right", fontsize=7)
    ax.set_ylim(-2.7, 2.7); ax.set_xlabel("time since start of record (s)"); ax.set_ylabel("acceleration, rest-corrected (g)")
    ax.set_title(title, fontsize=9); ax.legend(fontsize=7, ncol=3, loc="lower right"); ax.grid(alpha=0.3)
    fig.text(0.01, 0.005, "KXTC9-2050, +-2 g, 100 Hz, 50 Hz sensor filter: the impact is clipped; the free-fall part is real.", fontsize=6.5)
    fig.tight_layout(rect=(0, 0.02, 1, 1)); fig.savefig(path); plt.close(fig)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log"); ap.add_argument("--out", required=True); ap.add_argument("--height-in", type=float, default=10.0)
    ap.add_argument("--name"); ap.add_argument("--shots")
    a = ap.parse_args(argv)
    name = a.name or os.path.splitext(os.path.basename(a.log))[0]
    hdr, rows, fd, ev, end, bad = parse_log(open(a.log, "rb").read())
    if not rows or hdr is None:
        raise SystemExit("no header or samples in %s" % a.log)
    if parse_log.gaps:
        print("WARNING: missing sample frames (expected, got): %s; the gate result is not valid across the gap" % parse_log.gaps)
    if end is not None and end[2] != len(rows):
        print("WARNING: END says %d samples, parsed %d (bad frames %d)" % (end[2], len(rows), bad))
    h10 = round(a.height_in * 10)
    if not 80 <= h10 <= 120:
        print("WARNING: height %.1f in is outside 8.0 to 12.0; the gate (dd_init) uses 10.0 in and so does this export" % a.height_in); h10 = 100
    if end is None:
        print("WARNING: no END frame: the recording is cut short, later events and samples may be missing")
    g = run_gate(rows, h10)
    if g.off is None:
        raise SystemExit("fewer than %d samples: no rest reading" % CAL_N)
    os.makedirs(a.out, exist_ok=True)
    with open(os.path.join(a.out, name + "-samples.csv"), "w", newline="") as fh:
        w = csv.writer(fh); w.writerow(["t_s", "x_mg_raw", "y_mg_raw", "z_mg_raw", "x_g", "y_g", "z_g", "mag_g"])
        for t, x, y, z in rows:
            c = [(x - g.off[0]) / 1000, (y - g.off[1]) / 1000, (z - g.off[2]) / 1000]
            w.writerow([t / 1000, x, y, z] + ["%.3f" % v for v in c] + ["%.3f" % math.sqrt(sum(v * v for v in c))])
    res = dict(name=name, header=hdr, samples=len(rows), bad_frames=bad, missing_frames=parse_log.gaps, rest_mean_mg=g.rest_mean, zero_g_offsets_mg=g.off, rest_magnitude_mg=g.rest_mag,
               height_in=h10 / 10, end_frame_seen=end is not None, min_freefall_ms=min_ff_ms(h10), fall_time_ms=fall_time_ms(h10), arms_ms=g.core.arms,
               events=[dict(e, cls_name=CLS[e["cls"]]) for e in g.events], fd_lines_from_board=[l for l, ok in fd], fd_checksums_ok=all(ok for _, ok in fd),
               lowg_runs_ms=[(rows[s][0], rows[e][0] if e < len(rows) else rows[-1][0]) for s, e in candidates(rows, g.off)], board_event_frame=ev)
    json.dump(res, open(os.path.join(a.out, name + "-events.json"), "w"), indent=1)
    shots = [a.out] + ([a.shots] if a.shots else [])
    for d in shots:
        os.makedirs(d, exist_ok=True)
    full = max(0, 0)
    for d in shots:
        plot(rows, g.off, g, 0, len(rows), os.path.join(d, "drop-det-real-%s-overview.png" % name), "%s: whole record, gate at %.1f in" % (name, a.height_in))
    for n, (s, e) in enumerate(candidates(rows, g.off), 1):
        lo, hi = max(0, s - 40), min(len(rows), e + 30)
        for d in shots:
            plot(rows, g.off, g, lo, hi, os.path.join(d, "drop-det-real-%s-c%d.png" % (name, n)), "%s: low-g stretch %d (%d ms), gate at %.1f in" % (name, n, (e - s) * 10, a.height_in))
    print(json.dumps({k: res[k] for k in ("samples", "bad_frames", "rest_mean_mg", "rest_magnitude_mg", "arms_ms", "events", "lowg_runs_ms")}))


if __name__ == "__main__":
    main()
