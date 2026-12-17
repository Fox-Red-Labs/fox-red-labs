#!/usr/bin/env python3
"""Side-by-side cycles of the default, sp and fast images from the logs (3 runs each, all cycle counts must be equal across runs).
  slow_table.py   (run from ports/liquid-dsp)"""
import re, glob
V = [("default", ["logs/host-run%d.txt" % i for i in (1, 2, 3)]), ("sp", ["logs/host-sp-run%d.txt" % i for i in (1, 2, 3)]), ("fast", ["logs/host-fast-run%d.txt" % i for i in (1, 2, 3)])]
def load(fn):
    cyc, err = {}, {}
    for ln in open(fn):
        m = re.match(r"^(\w+)\s+(\d+)\s+(\d+)/(\d+)\s+(PASS|FAIL)\s+(\S+)\s+(\d+)", ln)
        if m: cyc[m.group(1)] = int(m.group(7)); err[m.group(1)] = float(m.group(6))
    return cyc, err
data = {}
for v, fns in V:
    runs = [load(f) for f in fns]
    same = all(r[0] == runs[0][0] for r in runs)
    data[v] = (runs[0][0], max(max(r[1].values()) for r in runs), same, sum(1 for _ in runs))
units = {"firdes_kaiser": 41, "firfilt_rrrf": 512, "iirfilt_rrrf": 512, "nco_crcf_mix_up": 256, "fft_256": 256, "fft_240": 240, "agc_crcf": 512, "qpsk_mf_out": 410, "qpsk_tx_iq": 410, "qpsk_rx_symbols": 410}
print("%-18s %12s %12s %12s | %9s %9s %9s | %s" % ("block", "default", "sp", "fast", "dflt/unit", "sp/unit", "fast/unit", "speed-up sp, fast (default cycles / variant cycles)"))
for b, u in units.items():
    c = [data[v][0][b] for v, _ in V]
    print("%-18s %12d %12d %12d | %9.1f %9.1f %9.1f | %.2fx %.2fx" % (b, c[0], c[1], c[2], c[0] / u, c[1] / u, c[2] / u, c[0] / c[1], c[0] / c[2]))
for v, _ in V:
    print("%s: cycle counts equal in 3 runs: %s; largest normalized error over 13 blocks and 3 runs: %.3e" % (v, data[v][2], data[v][1]))
