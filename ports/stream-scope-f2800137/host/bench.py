#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Measurements for the scope example (board/main.c). One run = start a stream, collect, ask the chip for its counters.

  bench.py <port> cost  <out prefix> [--seconds 10]     cycles scope_sample() adds to the interrupt, per channel count
  bench.py <port> run   <out prefix> --nch N --dec D --period P --seconds S [--mode free|trig]
  bench.py <port> search <out prefix> --nch N [--seconds 15] [--fixed50k]     highest rate that streams with nothing lost
interrupt rate = 120 MHz / (P + 1); sample rate = interrupt rate / D.
"""
import argparse
import struct
import sys
import time

import serial

import scope_read as sr

SYSCLK = 120e6


def read_for(ser, seconds, chunks):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        d = ser.read(16384)
        if d:
            chunks.append((time.monotonic(), d))


def query(ser, chunks, sess_probe):
    """Send Q and read until a user frame holding the counters arrives (the stream keeps flowing meanwhile)."""
    n0 = len(chunks)
    ser.write(sr.command("Q"))
    end = time.monotonic() + 8
    p = sr.Parser(); got = None
    while time.monotonic() < end and got is None:
        d = ser.read(16384)
        if d:
            chunks.append((time.monotonic(), d))
            for f in p.feed(d):
                if f.is_user:
                    got = sr.user_words(f)
    return got


def counters(w):
    u32 = lambda i: w[i] | (w[i + 1] << 16)
    return {"store_n": u32(0), "store_sum": u32(2), "store_min": u32(4), "store_max": u32(6),
            "skip_n": u32(8), "skip_sum": u32(10), "skip_min": u32(12), "skip_max": u32(14),
            "base_min": u32(16), "isr_n": u32(18), "isr_sum": u32(20), "isr_max": u32(22), "elapsed": u32(24),
            "drops": w[26], "state": w[27], "frames_sent": w[28]}


def run(ser, nch, dec, period, seconds, mode="free"):
    ser.write(sr.command("X")); time.sleep(0.4); ser.reset_input_buffer()
    ser.write(sr.command("P", period))
    ser.write(sr.command("Z"))
    ser.write(sr.command("S" if mode == "free" else "A", dec, nch))
    chunks = []
    read_for(ser, seconds, chunks)
    w = query(ser, chunks, None)
    ser.write(sr.command("X")); time.sleep(0.2)
    ramp = [0] + ([3] if nch > 3 else [])
    s = sr.Session(keep=False, ramp=ramp)
    pts = []
    for t, d in chunks:
        s.feed(d, t)
        pts.append((t, s.nsamples))
    r_fit = None
    if len(pts) > 50 and pts[-1][0] - pts[0][0] > 4:
        pts2 = [p for p in pts if p[0] - pts[0][0] > 0.5]
        n = len(pts2); mt = sum(p[0] for p in pts2) / n; mn = sum(p[1] for p in pts2) / n
        sxx = sum((p[0] - mt) ** 2 for p in pts2); sxy = sum((p[0] - mt) * (p[1] - mn) for p in pts2)
        r_fit = sxy / sxx          # samples per Mac second
    r = s.result(); r["t_first"] = s.t_first; r["t_last"] = s.t_last; r["bytes"] = s.bytes_in
    r["ramp_missing"], r["ramp_repeated"], r["ramp_other"] = s.ramp_missing, s.ramp_repeated, s.ramp_other
    r["ramp_by"] = s.ramp_by
    r["desc"] = s.desc; r["fit"] = r_fit
    c = counters(w) if w else None
    return r, c


def describe(nch, dec, period, seconds, r, c):
    irq = SYSCLK / (period + 1); rate = irq / dec
    wall = (r["t_last"] - r["t_first"]) if r["t_last"] else float("nan")
    ok = r["lost_frames"] == 0 and r["bad_crc"] == 0 and r["dropped_samples"] == 0 and r["ramp_missing"] == 0 and r["ramp_repeated"] == 0 and r["ramp_other"] == 0 and r["samples"] > 0
    lines = ["nch %d decimation %d period %d: interrupt %.1f Hz, %.1f samples/s asked, %.1f s of data, %d bytes (%.0f B/s)" %
             (nch, dec, period, irq, rate, wall, r["bytes"], r["bytes"] / wall if wall else 0),
             "  frames %d lost %d repeated %d bad-crc %d skipped-bytes %d; samples %d, dropped-by-chip %d; ramp (ch0%s) missing %d repeated %d other %d"
             % (r["frames"], r["lost_frames"], r["dup_frames"], r["bad_crc"], r["skipped_bytes"], r["samples"], r["dropped_samples"],
                " + ch3" if 3 in r["ramp_by"] else "", r["ramp_missing"], r["ramp_repeated"], r["ramp_other"]),
             "  ramp per channel (missing, repeated, other): " + ", ".join("ch%d %s" % (k, tuple(v)) for k, v in sorted(r["ramp_by"].items())),
             "  received sample rate %.1f per second (samples / chip time from clear to query)" % (r["samples"] / (c["elapsed"] / SYSCLK) if c else 0)]
    if c:
        base = c["base_min"]
        for k in ("store", "skip"):
            n = c[k + "_n"]
            if n:
                lines.append("  scope_sample %s calls: n %d  raw counts min %d mean %.2f max %d  net of timer reads (base %d): min %d mean %.2f max %d" %
                             (k, n, c[k + "_min"], c[k + "_sum"] / n, c[k + "_max"], base, c[k + "_min"] - base, c[k + "_sum"] / n - base, c[k + "_max"] - base))
        el = c["elapsed"] / SYSCLK
        tot = (c["store_sum"] - c["store_n"] * base) + (c["skip_sum"] - c["skip_n"] * base)
        lines.append("  chip: %d interrupts in %.3f s = %.1f Hz; interrupt time %.2f %% of CPU (mean %.1f counts, max %d); scope_sample share %.3f %% of CPU; chip drops %d; frames %d"
                     % (c["isr_n"], el, c["isr_n"] / el, 100.0 * c["isr_sum"] / c["elapsed"], c["isr_sum"] / max(1, c["isr_n"]), c["isr_max"],
                        100.0 * tot / c["elapsed"], c["drops"], c["frames_sent"]))
    if r.get("fit") and ok and r["desc"] and r["desc"]["mode"] == 0:
        lines.append("  clock: line fit of arrival time against sample count gives %.2f samples per Mac second against %.2f expected: chip %+.3f %% (USB read-chunk timing, so about 0.05 %% resolution)" % (r["fit"], rate, (r["fit"] / rate - 1) * 100))
    lines.append("  RESULT: %s" % ("CLEAN" if ok else "LOSS"))
    return lines, ok, rate


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port"); ap.add_argument("what", choices=["cost", "run", "search"]); ap.add_argument("prefix")
    ap.add_argument("--baud", type=int, default=921600)
    ap.add_argument("--nch", type=int, default=1); ap.add_argument("--dec", type=int, default=1); ap.add_argument("--period", type=int, default=2399)
    ap.add_argument("--seconds", type=float, default=10); ap.add_argument("--mode", default="free")
    ap.add_argument("--confirm", type=int, default=3); ap.add_argument("--confirm-seconds", type=float, default=60)
    ap.add_argument("--refine-from", type=float, default=0, help="search: start from this clean rate and go up")
    ap.add_argument("--fixed50k", action="store_true", help="search: keep the interrupt at 50 kHz and step the decimation")
    a = ap.parse_args()
    ser = serial.Serial(a.port, a.baud, timeout=0.05)
    out = open(a.prefix + "-summary.txt", "w")

    def emit(lines):
        for ln in lines:
            print(ln); out.write(ln + "\n"); out.flush()

    if a.what == "run":
        r, c = run(ser, a.nch, a.dec, a.period, a.seconds, a.mode)
        emit(describe(a.nch, a.dec, a.period, a.seconds, r, c)[0])
    elif a.what == "cost":
        for nch in (1, 2, 4, 8):
            emit(["== channels %d, every call stores (decimation 1, interrupt 1,831 Hz), free run" % nch])
            r, c = run(ser, nch, 1, 65535, a.seconds, "free"); emit(describe(nch, 1, 65535, a.seconds, r, c)[0])
            if nch > 1:       # the example triggers on channel 1 (the sine), so one channel cannot be armed
                emit(["== channels %d, every call stores (decimation 1, interrupt 1,831 Hz), triggered, pre 64 post 192" % nch])
                r, c = run(ser, nch, 1, 65535, a.seconds * 2.5, "trig"); emit(describe(nch, 1, 65535, a.seconds * 2.5, r, c)[0])
            dec = {1: 4, 2: 6, 4: 12, 8: 20}[nch]
            emit(["== channels %d at the 50 kHz interrupt, decimation %d, free run (stores 1 call in %d)" % (nch, dec, dec)])
            r, c = run(ser, nch, dec, 2399, a.seconds, "free"); emit(describe(nch, dec, 2399, a.seconds, r, c)[0])
    else:
        # search downward from a rate above the expected capacity until a 15 s run is clean, then confirm with long runs
        cap = {1: 43945, 2: 21973, 4: 8789, 8: 3972}[a.nch]       # what the line can carry with 256-byte frames: 93,750 B/s x payload share / bytes per sample
        if a.fixed50k:
            dec = max(1, int(50000 // (cap * 0.93)))
            def params(d): return (d, 2399)
            nxt = lambda d: d + 1
            cur = dec
        else:
            rate = cap * 0.93
            def params(rt): return (1, int(round(SYSCLK / rt)) - 1)
            nxt = lambda rt: rt * 0.97
            cur = rate
        if a.refine_from and not a.fixed50k:
            cur = a.refine_from
            emit(["# refine upward from %.1f samples/s in 3 percent steps, %d s runs, until a run loses data" % (cur, a.seconds)])
            last_ok = None
            while True:
                nr = cur * 1.03
                d, p = params(nr)
                lines, ok, rr = describe(a.nch, d, p, a.seconds, *run(ser, a.nch, d, p, a.seconds)); emit(lines)
                if not ok: break
                last_ok = cur = nr
            if last_ok is None:
                emit(["# nothing above the start rate was clean"]); ser.close(); out.close(); return
            cur = last_ok
        emit(["# search, %d s runs" % a.seconds])
        while not a.refine_from:
            d, p = params(cur)
            lines, ok, rr = describe(a.nch, d, p, a.seconds, *run(ser, a.nch, d, p, a.seconds)); emit(lines)
            if ok or (a.fixed50k and cur > 400) or (not a.fixed50k and cur < 200): break
            cur = nxt(cur)
        for attempt in range(6):
            emit(["# confirm: %d runs of %d s at decimation %d, period %d" % (a.confirm, a.confirm_seconds, params(cur)[0], params(cur)[1])])
            allok = True
            for k in range(a.confirm):
                d, p = params(cur)
                lines, ok, rr = describe(a.nch, d, p, a.confirm_seconds, *run(ser, a.nch, d, p, a.confirm_seconds)); emit(["confirm run %d" % (k + 1)] + lines)
                allok = allok and ok
                if not ok: break           # no point finishing the other runs of a failed attempt
            if allok: break
            emit(["# a confirm run lost data; stepping down and repeating"])
            cur = nxt(cur)
        d, p = params(cur)
        emit(["# HIGHEST CLEAN: nch %d decimation %d period %d = %.1f samples/s" % (a.nch, d, p, SYSCLK / (p + 1) / d)])
        base_rate = SYSCLK / (p + 1) / d
        for factor in (() if a.fixed50k else (1.10, 1.50)):
            for k in range(a.confirm):
                pp = int(round(SYSCLK / (base_rate * factor))) - 1
                emit(["# pushed past: x%.2f = %.1f samples/s, run %d" % (factor, SYSCLK / (pp + 1), k + 1)])
                lines, ok, rr = describe(a.nch, 1, pp, a.seconds, *run(ser, a.nch, 1, pp, a.seconds)); emit(lines)
    ser.close(); out.close()


if __name__ == "__main__":
    main()
