#!/usr/bin/env python3
"""Turn the diag image's output (R and W lines, from host/slow_trace.py --cmds R,W) into one line per timed window:
cycles, soft-double routine calls made from liquid's code (and the cycles spent inside them), double libm calls (and their cycles, which include
the runtime routines they call inside the C library). Usage: slow_analyze.py <trace file> [<trace file> ...]"""
import sys, re
# snapshot index pairs, in the order ld_test.c calls ld_cycles() (31 calls in one run)
WIN = [("firdes_kaiser 41 taps", 0, 1), ("firfilt_rrrf create", 1, 2), ("firfilt_rrrf 512 samples", 3, 4), ("iirfilt design", 5, 6), ("iirfilt 512 samples", 7, 8),
       ("nco create", 9, 10), ("nco mix up 256", 11, 12), ("fft_256 plan", 13, 14), ("fft_256 execute", 14, 15), ("fft_240 plan", 16, 17), ("fft_240 execute", 17, 18),
       ("agc create", 19, 20), ("agc_crcf 512 samples", 21, 22), ("qpsk modulate 410", 23, 24), ("qpsk interpolator 410", 25, 26), ("qpsk matched filter 410", 27, 28),
       ("qpsk demodulate 410", 29, 30)]
def load(fn):
    snaps, names = {}, None
    for ln in open(fn):
        if ln.startswith("W names"):
            names = ln.split()[2:]; continue
        m = re.match(r"W (\d+) (\d+) (.*)", ln)
        if m:
            i, cyc, rest = int(m.group(1)), int(m.group(2)), m.group(3)
            p, l = rest.split("|")
            snaps[i] = (cyc, [tuple(map(int, x.split(":"))) for x in p.split()], [tuple(map(int, x.split(":"))) for x in l.split()])
    return snaps, names
for fn in sys.argv[1:]:
    snaps, names = load(fn)
    prim_names = names[:names.index("|")]; lib_names = names[names.index("|") + 1:]
    print("== %s" % fn)
    print("%-26s %11s | %8s %10s %5s | %7s %10s %5s | %s" % ("window", "cycles", "prim n", "prim cyc", "%", "libm n", "libm cyc", "%", "detail (n:cycles)"))
    for lab, a, b in WIN:
        ca, pa, la = snaps[a]; cb, pb, lb = snaps[b]
        cyc = (cb - ca) & 0xFFFFFFFF
        dp = [(pb[k][0] - pa[k][0], pb[k][1] - pa[k][1]) for k in range(len(pa))]
        dl = [(lb[k][0] - la[k][0], lb[k][1] - la[k][1]) for k in range(len(la))]
        pn = sum(x[0] for x in dp); pc = sum(x[1] for x in dp); ln = sum(x[0] for x in dl); lc = sum(x[1] for x in dl)
        det = " ".join("%s=%d:%d" % (prim_names[k], dp[k][0], dp[k][1]) for k in range(len(dp)) if dp[k][0]) + " ; " + " ".join("%s=%d:%d" % (lib_names[k], dl[k][0], dl[k][1]) for k in range(len(dl)) if dl[k][0])
        print("%-26s %11d | %8d %10d %5.1f | %7d %10d %5.1f | %s" % (lab, cyc, pn, pc, 100.0 * pc / cyc if cyc else 0, ln, lc, 100.0 * lc / cyc if cyc else 0, det))
