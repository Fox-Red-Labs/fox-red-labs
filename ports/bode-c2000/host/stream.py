"""Live data stream and interrupt-cost measurements.

  python3 stream.py <port> stream <out prefix> --dec 14 --seconds 60     stream two signals, check the sequence, check the content
  python3 stream.py <port> cpu <out prefix> --seconds 5                  interrupt time and main-loop capacity, loop off / on / injecting / streaming
  python3 stream.py <port> sweepcost <out prefix>                        interrupt time while a frequency point is measured

stream: the chip sends one 8-byte frame every <dec> interrupts (y in 0.1 mV, d in 1e-5 of duty); the loop runs with a 200 Hz injection.
The host checks the 16-bit sequence counter for gaps, the byte sums, the chip's own dropped counter, and correlates the streamed samples
with the injection to compare y/d with the exact plant gain and phase. With --fit the arrival times of the frames give the chip's sample clock against the Mac.
"""
import argparse
import sys
import time
import numpy as np
import chip
import model

FRAME_BYTES = 8


def stream(port, prefix, dec, seconds, m=20, amp=2000, fit=False):
    c = chip.Chip(port)
    c.send("S", 0); time.sleep(0.3); c.ser.reset_input_buffer(); c.buf.clear()
    c.send("Z"); c.send("S", dec, m, amp)
    t0 = time.monotonic(); rows = []; end = t0 + seconds; resync0 = c.resyncs
    while time.monotonic() < end:
        for t, kind, p in c.pump():
            if kind == "s":
                rows.append((t,) + p)
    c.send("Q"); st = None          # the chip's own statistics while it is still streaming; the stream frames that arrive meanwhile are kept
    t1 = time.monotonic()
    while st is None and time.monotonic() < t1 + 3:
        for t, kind, p in c.pump():
            if kind == "s": rows.append((t,) + p)
            elif p[0] == 0x51: st = chip.struct.unpack("<IIIIIHHI", p[1])
    c.send("S", 0)                    # stop, then collect the frames still in flight
    t1 = time.monotonic()
    while time.monotonic() < t1 + 0.6:
        for t, kind, p in c.pump():
            if kind == "s": rows.append((t,) + p)
    c.close()
    tt = np.array([r[0] for r in rows]); seq = np.array([r[1] for r in rows], dtype=np.int64)
    y = np.array([r[2] for r in rows], float); d = np.array([r[3] for r in rows], float)
    # unwrap the 16-bit sequence
    un = seq.copy(); wraps = 0
    for i in range(1, len(un)):
        if seq[i] < seq[i - 1] and seq[i - 1] - seq[i] > 32768: wraps += 1
        un[i] = seq[i] + 65536 * wraps
    gaps = np.diff(un) - 1
    lost = int(np.sum(gaps[gaps > 0])); dup = int(np.sum(gaps < 0))
    n = len(rows); span = un[-1] - un[0] + 1
    lines = ["decimation %d: %.1f frames per second sent by the chip, %d bytes per second on the wire (%.1f %% of the 11,520 a second a 115200 baud line carries)"
             % (dec, 20000.0 / dec, FRAME_BYTES * 20000 // dec, 100.0 * FRAME_BYTES * 20000.0 / dec / 11520),
             "received %d frames in %.1f s, sequence %d to %d: lost %d, out of order or repeated %d, bytes dropped while resynchronising %d"
             % (n, seconds, un[0], un[-1], lost, dup, c.resyncs - resync0)]
    # content check: correlate with the injection over whole periods. Sample j of the chip is at ISR (seq+1)*dec-1; the injection phase there is 2 pi m j / 2000.
    fr = 20000.0 / dec; f_inj = m * 10.0
    skip = int(fr * 0.5)
    jj = (un + 1) * dec - 1
    th = 2 * np.pi * (m * jj % 2000) / 2000.0
    sel = np.where(un >= un[0] + skip)[0]
    cyc = np.floor((len(sel) * dec * f_inj / 20000.0)) * 20000.0 / (dec * f_inj)   # whole periods only
    sel = sel[: int(round(cyc))]
    Xy = np.sum(y[sel] * np.exp(-1j * th[sel])); Xd = np.sum(d[sel] * np.exp(-1j * th[sel]))
    Pm = (Xy / 10000.0) / (Xd / 100000.0)      # y in 0.1 mV, d in 1e-5 of duty
    Pe = model.plant_z(f_inj)[0]
    gdb = 20 * np.log10(abs(Pm) / abs(Pe)); pdeg = float(np.degrees(np.angle(Pm / Pe)))
    lines.append("content: y/d at %.0f Hz from %d streamed samples = %.3f dB, %.2f deg; exact %.3f dB, %.2f deg; difference %+.3f dB, %+.2f deg"
                 % (f_inj, len(sel), 20 * np.log10(abs(Pm)), np.degrees(np.angle(Pm)), 20 * np.log10(abs(Pe)), np.degrees(np.angle(Pe)), gdb, pdeg))
    lines.append("chip counters at the end: %d frames made (sequence %d), %d dropped on the chip because its buffer was full" % (st[5] + 0, st[5], st[4]))
    lines.append("range: y %d to %d x0.1 mV, d %d to %d (1e-5 of duty)" % (y.min(), y.max(), d.min(), d.max()))
    if fit:
        k = (un - un[0]).astype(float); A = np.vstack([tt - tt[0], np.ones_like(tt)]).T
        slope = np.linalg.lstsq(A, k, rcond=None)[0][0]            # frames per Mac second
        chip_rate = 20000.0 / dec
        resid = k - A @ np.linalg.lstsq(A, k, rcond=None)[0]
        lines.append("clock: line fit of %d frame arrival times over %.1f s gives %.3f frames per Mac second against %.3f expected from a 20,000 Hz interrupt: chip %+.4f %% (residual spread %.1f frames, so the fit resolves about %.4f %%)"
                     % (n, tt[-1] - tt[0], slope, chip_rate, (slope / chip_rate - 1) * 100, np.std(resid), np.std(resid) / (chip_rate * (tt[-1] - tt[0])) * 100))
    ok = lost == 0 and dup == 0 and st[4] == 0 and abs(gdb) < 0.5 and abs(pdeg) < 2.0 and c.resyncs == resync0
    lines.append("RESULT: %s (no lost frame, content within 0.5 dB and 2 deg)" % ("PASS" if ok else "FAIL"))
    open(prefix + "-summary.txt", "w").write("\n".join(lines) + "\n"); print("\n".join(lines))
    np.savetxt(prefix + "-head.csv", np.column_stack([un[:2000], y[:2000], d[:2000]]), fmt="%d", delimiter=",", header="seq,y_0p1mV,d_1e5duty", comments="")
    return 0 if ok else 1


def cpu(port, prefix, seconds, dec_list=(16, 14)):
    c = chip.Chip(port)
    c.send("S", 0); time.sleep(0.3)
    conds = [("loop interrupt off", dict(loop=0)), ("loop on, quiet (no injection)", dict(loop=1)),
             ("loop on, injecting 200 Hz", dict(loop=1, dec=65000, m=20))]
    for dec in dec_list:
        conds.append(("loop on, injecting, streaming 1 frame per %d interrupts" % dec, dict(loop=1, dec=dec, m=20)))
    res = []
    for name, cfg in conds:
        c.send("S", 0); c.send("L", cfg["loop"])
        if "dec" in cfg: c.send("S", cfg["dec"], cfg["m"], 2000)
        time.sleep(1.0); c.ser.reset_input_buffer(); c.buf.clear()
        c.send("Z"); t0 = time.monotonic()
        while time.monotonic() < t0 + seconds: c.pump()
        st = c.stats(); res.append((name, st, dict(cfg)))
    c.send("S", 0); c.send("L", 1); c.close()
    base = res[0][1]["main_passes"]
    # main passes per chip second are not known directly: use the interrupt count (20 kHz) for the loop-on rows, and the Mac time for all rows
    lines = ["%-62s %10s %10s %9s %10s %12s %8s" % ("condition", "avg count", "max count", ">250", "ISR %CPU", "main passes/s", "busy %")]
    rows = []
    t_main = {}
    for name, st, cfg in res:
        avg = st["isr_sum"] / st["isr_count"] if st["isr_count"] else 0.0
        pct = avg * 20000.0 / 120e6 * 100 if st["isr_count"] else 0.0
        t_win = st["isr_count"] / 20000.0 if st["isr_count"] else seconds
        rows.append((name, avg, st["isr_max"], st["isr_over"], pct, st["main_passes"] / (t_win if cfg["loop"] else seconds)))
    base_rate = rows[0][5]
    for name, avg, mx, ov, pct, rate in rows:
        lines.append("%-62s %10.1f %10d %9d %10.2f %12.0f %8.2f" % (name, avg, mx, ov, pct, rate, 100.0 * (1 - rate / base_rate)))
    open(prefix + "-summary.txt", "w").write("\n".join(lines) + "\n"); print("\n".join(lines))
    return 0


def sweepcost(port, prefix, m=20):
    """Interrupt time while one frequency point is measured (2,000 settling samples with injection, then 2,000 correlated samples), three points."""
    c = chip.Chip(port); lines = []
    for i in range(3):
        c.send("Z"); c.point(m); st = c.stats()
        lines.append("point %d (%d Hz): %d interrupts, average %.1f counts, maximum %d counts, %.2f %% of the CPU on average (6,000 counts a period)"
                     % (i + 1, m * 10, st["isr_count"], st["isr_sum"] / st["isr_count"], st["isr_max"], st["isr_sum"] / st["isr_count"] * 20000.0 / 120e6 * 100))
    c.close(); open(prefix + "-summary.txt", "w").write("\n".join(lines) + "\n"); print("\n".join(lines)); return 0


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("port"); ap.add_argument("mode", choices=["stream", "cpu", "sweepcost"]); ap.add_argument("prefix")
    ap.add_argument("--dec", type=int, default=16); ap.add_argument("--seconds", type=float, default=60)
    ap.add_argument("--fit", action="store_true")
    a = ap.parse_args()
    sys.exit(stream(a.port, a.prefix, a.dec, a.seconds, fit=a.fit) if a.mode == "stream" else cpu(a.port, a.prefix, a.seconds) if a.mode == "cpu" else sweepcost(a.port, a.prefix))
