#!/usr/bin/env python3
"""Cut the write loop short at random moments until the database opens wrong, then dump the key-value partition.
  python3 -I host/cut_hunt.py [--max 300] [--out logs/cut-hunt.txt]"""
import argparse, random, re, sys, time, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from armink import Console, Ocd, kv
ap = argparse.ArgumentParser(); ap.add_argument("--max", type=int, default=300); ap.add_argument("--out", default="logs/cut-hunt.txt")
ap.add_argument("--seed", type=int, default=None); a = ap.parse_args()
seed = a.seed if a.seed is not None else int(time.time()) & 0xffffff
rnd = random.Random(seed); c = Console(); o = Ocd(); time.sleep(1)
f = open(a.out, "w")
def out(s): print(s, flush=True); f.write(s + "\n"); f.flush()
def boot():
    c.buf = b""; o.reset(); m = c.wait(r"READY [^\n]*\n[\s\S]*letter:/\$ ", 20)
    return kv(re.search(r"READY[^\n]*", m.group(0)).group(0)) if m else None
out(f"HUNT seed={seed}"); boot(); c.cmd("kvwipe", r"KVOPEN[^\n]*\n", 60)
for i in range(a.max):
    c.buf = b""; c.send("kvloop"); c.wait(r"LOOP start seq=(\d+)\r?\n", 10)
    d = rnd.uniform(0.03, 2.5); t0 = time.time()
    while time.time() - t0 < d: c.read_some(0.01)
    o.reset(); b = boot()
    m, t = c.cmd("kvverify", r"KVVERIFY[^\n]*\n", 30)
    line = re.search(r"KVVERIFY[^\n]*", t).group(0).strip() if m else "none"
    v = kv(line) if m else {}
    if not b or v.get("ok") != 1:
        out(f"FAIL at cut {i} delay={d:.3f} boot={b} {line}")
        m, t = c.cmd("hexd 0x50000 0x4000", r"HEXD_END", 60); out("DUMP_KV_BEGIN"); out(t); out("DUMP_KV_END"); break
    if i % 10 == 0: out(f"cut {i} ok {line}")
else:
    out("NO FAILURE in %d cuts" % a.max)
o.close(); c.close()
