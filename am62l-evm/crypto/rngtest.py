#!/usr/bin/env python3
"""On the board. Read /dev/hwrng, report rate and FIPS 140-2 (monobit, poker, runs, long run) on 20000-bit blocks, as rngtest does.
usage: rngtest.py SECONDS  -> one JSON line (bytes read, kB/s, blocks, blocks failed per test)."""
import sys, time, json
secs = float(sys.argv[1]); f = open("/dev/hwrng", "rb", buffering=0)
data = b""; t0 = time.time()
while time.time() - t0 < secs: data += f.read(4096)
dt = time.time() - t0
def fips(b):
    bits = bin(int.from_bytes(b, "big"))[2:].zfill(20000); ones = bits.count("1"); fail = []
    if not 9725 < ones < 10275: fail.append("monobit")
    nib = [int(bits[i:i+4], 2) for i in range(0, 20000, 4)]; c = [nib.count(v) for v in range(16)]
    x = 16/5000 * sum(v * v for v in c) - 5000
    if not 2.16 < x < 46.17: fail.append("poker")
    runs = {0: [0]*7, 1: [0]*7}; i = 0; longrun = False
    while i < 20000:
        j = i
        while j < 20000 and bits[j] == bits[i]: j += 1
        L = j - i; runs[int(bits[i])][min(L, 6)] += 1; longrun |= L >= 26; i = j
    lim = [(2315, 2685), (1114, 1386), (527, 723), (240, 384), (103, 209), (103, 209)]
    if any(not (lim[k-1][0] <= runs[b][k] <= lim[k-1][1]) for b in (0, 1) for k in range(1, 7)): fail.append("runs")
    if longrun: fail.append("longrun")
    return fail
blocks = len(data) // 2500; fails = {}
for k in range(blocks):
    for t in fips(data[k*2500:(k+1)*2500]): fails[t] = fails.get(t, 0) + 1
print(json.dumps({"bytes": len(data), "kBps": round(len(data) / dt / 1000, 2), "blocks": blocks, "failed_blocks": fails}))
