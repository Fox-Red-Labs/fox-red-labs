#!/usr/bin/env python3
"""Count what a cut hunt log (logs/g3519-cut-hunt.txt) covered: cuts by kind, which flash call was active at the reset, key in flight, flash controller status.
  python3 -I host/hunt_stats.py logs/g3519-cut-hunt-part1.txt logs/g3519-cut-hunt-part2.txt logs/g3519-cut-hunt-part3.txt"""
import re, sys, collections
t = [l for f in sys.argv[1:] for l in open(f).read().splitlines()]
allc = [l for l in t if l.startswith("cut ") and " how=" in l]
cuts = [l for l in allc if "KVVERIFY ok=" in l]          # cuts that came back with a verdict
noverdict = len(allc) - len(cuts)
how = collections.Counter(re.search(r"how=(\S+)", l).group(1) for l in cuts)
fop = collections.Counter(re.search(r"flash_call=(\w+)", l).group(1) if "flash_call=" in l else "unknown" for l in cuts)
key = collections.Counter(re.search(r"inflight\[(\w+)", l).group(1)[:1] if "inflight[" in l else "?" for l in cuts)
inprog = sum("in progress at reset" in l for l in cuts)
done = sum(("cmd_status=0x3" in l) for l in cuts)
ok = sum(("KVVERIFY ok=1" in l and "boot_kv_rc=0" in l) for l in cuts)
print(f"cuts logged={len(allc)} with a verdict={len(cuts)} (without: {noverdict}) verdict ok={ok} data failures={len(cuts) - ok}")
print("by kind", dict(how)); print("flash call active at the reset (marker)", dict(fop)); print("key in flight: r=record, c=ctr, n=none", dict(key))
print(f"injected cuts with the flash command still in progress at the reset: {inprog}; already finished (status 0x3): {done}")
for k in ("inj-program", "inj-erase"):
    sel = [l for l in cuts if f"how={k}" in l]
    print(k, "cuts", len(sel), "in progress", sum("in progress at reset" in l for l in sel), "finished", sum("cmd_status=0x3" in l for l in sel))
