#!/usr/bin/env python3
"""Tables from the host logs: summarize.py logs/host-run3.txt [logs/float-run1.txt]  (prints markdown)"""
import re, sys, collections

def rows(path):
    out = {}
    for l in open(path):
        if l.startswith("ROW "):
            d = dict(kv.split("=", 1) for kv in l[4:].split())
            r = {k: (float(v) if re.match(r"^-?[\d.]+$", v) else v) for k, v in d.items()}
            if d["name"] not in out or "snr" not in out[d["name"]]:
                out[d["name"]] = r      # a proof row (whole clip, with SNR) is kept over a later grid row of the same setting
    return out

fx = rows(sys.argv[1])
fl = rows(sys.argv[2]) if len(sys.argv) > 2 else {}
print("Proof configurations (whole clip, fixed point):\n")
print("| Setting | Bit rate (kbit/s) | Segmental SNR (dB) | Encode, percent of real time | Decode, percent of real time | Stack high-water (B) |\n|---|---|---|---|---|---|")
for n, r in fx.items():
    if "snr" in r:
        print("| %s | %.2f | %.1f | %.1f | %.1f | %d |" % (n, r["kbps"], r["snr"], r["enc_pct"], r["dec_pct"], r["hwm"]))
for kind, wide, cs in (("nb", 0, [1, 2, 3, 5, 8, 10]), ("wb", 1, [1, 3, 5, 10])):
    for what, key in (("encode", "enc_pct"), ("decode", "dec_pct")):
        print("\n%s %s, percent of real time per 20 ms frame, fixed point (columns: complexity; %s)\n" % (kind, what, "float in brackets" if fl else ""))
        print("| Quality | " + " | ".join("c%d" % c for c in cs) + " |\n|---|" + "---|" * len(cs))
        for q in range(11):
            cells = []
            for c in cs:
                n = "%s-q%d-c%d" % (kind, q, c)
                a = fx.get(n); b = fl.get(n)
                cells.append("%.1f" % a[key] + (" (%.1f)" % b[key] if b else "") if a else "-")
            print("| %d | " % q + " | ".join(cells) + " |")
