#!/usr/bin/env python3
"""Medians from the run logs in logs/. Usage: summarize.py [logdir]  (prints plain text)."""
import re, statistics, sys, os

d = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "logs")
med = statistics.median


def rd(name):
    p = os.path.join(d, name)
    return open(p).read() if os.path.exists(p) else ""


# STREAM: threads -> kernel -> list of best rates (MB/s)
s = rd("stream.log")
runs = {}
cur = None
for line in s.splitlines():
    m = re.match(r"=== threads=(\d+) run=(\d+)", line)
    if m:
        cur = int(m.group(1))
    m = re.match(r"(Copy|Scale|Add|Triad):\s+([\d.]+)", line)
    if m and cur:
        runs.setdefault(cur, {}).setdefault(m.group(1), []).append(float(m.group(2)))
for t, k in sorted(runs.items()):
    for name, v in k.items():
        print(f"stream threads={t} {name}: median {med(v):.1f} MB/s of {v}")

# openssl: multi=N run -> algorithm -> 8192 and 16384 columns (kB/s)
s = rd("openssl.log")
cur = None
res = {}
for line in s.splitlines():
    m = re.match(r"=== (armcap0 \(crypto extensions off\) )?multi=(\d+) run=(\d+)", line)
    if m:
        cur = ("armcap0-" if m.group(1) else "") + "multi" + m.group(2)
        continue
    m = re.match(r"(?i)(aes-256-gcm|sha256)\s+(.*)", line)
    if m and cur:
        cols = [float(x.rstrip("k")) for x in m.group(2).split()]
        res.setdefault((cur, m.group(1).lower()), []).append(cols)
for (c, a), v in sorted(res.items()):
    print(f"openssl {c} {a}: 8192B median {med(x[4] for x in v)/1000:.1f} MB/s, 16384B median {med(x[5] for x in v)/1000:.1f} MB/s, runs {len(v)}")

# compile
s = rd("compile.log")
ct = {}
for line in s.splitlines():
    m = re.match(r"compile j=(\d+) run=(\d+) rc=(\d+) wall_s=([\d.]+)", line)
    if m and m.group(3) == "0":
        ct.setdefault(int(m.group(1)), []).append(float(m.group(4)))
for j, v in sorted(ct.items()):
    print(f"compile j={j}: median {med(v):.2f} s of {v}")
