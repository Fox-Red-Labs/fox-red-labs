#!/usr/bin/env python3
"""How much of the power-loss loop is spent inside a block erase or program call?

  python3 ports/littlefs/host/coverage.py --n 200 --addr 0x2020xxxx

Halts the running power-loss image at random moments through OpenOCD, reads `lfs_in_op` (0 idle, 1 inside the
erase call, 2 inside the program call) and resumes. The share of halts that find it non-zero is the share of
random reset moments that land while flash is being changed. It says how hard the power-loss test pushes.
Get the address with: tiarmnm out/powerloss/littlefs-powerloss.out | grep lfs_in_op
"""
import argparse, os, random, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import powerloss

ap = argparse.ArgumentParser(); ap.add_argument("--n", type=int, default=200); ap.add_argument("--addr", required=True)
ap.add_argument("--probe", required=True, help="the board probe serial (xdsdfu -e)"); ap.add_argument("--log", default="coverage.log")
a = ap.parse_args()
o = powerloss.Ocd(a.probe); rnd = random.Random(1)
def cmd(c):
    o.s.sendall(c.encode() + b"\n"); time.sleep(0.02)
    out = b""
    try:
        while True:
            d = o.s.recv(4096); out += d
            if len(d) < 4096: break
    except Exception: pass
    return out.decode("latin1")
cmd("reset run"); time.sleep(1.0)
counts = {0: 0, 1: 0, 2: 0}
for i in range(a.n):
    time.sleep(rnd.uniform(0, 0.2))
    cmd("halt"); r = cmd(f"mdw {a.addr}"); cmd("resume")
    m = re.search(r":\s*([0-9a-f]{8})", r.split("mdw")[-1] if "mdw" in r else r)
    v = int(m.group(1), 16) if m else -1
    counts[v] = counts.get(v, 0) + 1
o.close()
n = sum(counts.values())
line = f"{n} random halts: idle {counts.get(0,0)}, inside erase {counts.get(1,0)}, inside program {counts.get(2,0)}, unreadable {counts.get(-1,0)}; in a flash call {100*(counts.get(1,0)+counts.get(2,0))/n:.0f} percent"
print(line); open(a.log, "w").write(line + "\n")
