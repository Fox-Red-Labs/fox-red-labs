#!/usr/bin/env python3
"""Reads the console logs of both boards (capture.py format: "[  1.234] text") and prints the SBS lines side by side.
  sbs_compare.py --st <log> [<log> ...] --ti <log> [<log> ...]
Each log contributes one round: its last complete boot round ("SBS boot" up to the lines WIRING.md lists: boot, oled, the N of N total, and for oled=present
four crc lines and i2cerr). A log with no complete round, or whose total is short (5 of 6), is INCOMPLETE and fails the run.
A line is compared by its key (the text before the value). "Must match" lines (oled, boot, crc, i2cerr, the final N of N) are MATCH when every run of both
boards printed the same text; timing lines (ms) and info lines are shown, never judged. A board whose own runs disagree is shown as UNSTABLE.
Exit status 0 when every must-match line matches, 1 otherwise, 2 when a board has no SBS lines at all."""
import argparse, re, sys

SBS = re.compile(r"\]\s*(SBS .*?)\s*$")
MARKER = "# flash tool returned"

def lines_of(path):
    """The SBS lines of a log (alive and button lines dropped) with None where run.sh / run_both.sh wrote the flash marker."""
    out = []
    for l in open(path, errors="replace"):
        if l.startswith(MARKER): out.append(None); continue
        m = SBS.search(l)
        if not m: continue
        t = m.group(1)
        if re.match(r"SBS (alive|button)\b", t): continue
        out.append(t)
    return out

def rounds(lines):
    """Splits at every 'SBS boot' line: one list per boot of the firmware. Marker entries are dropped (a boot can straddle the flash marker)."""
    rs = []
    for t in lines:
        if t is None: continue
        if re.match(r"SBS boot\b", t): rs.append([])
        if rs: rs[-1].append(t)
    return rs

def missing(rd):
    """Which required lines a round lacks, per WIRING.md 'What the console should show'."""
    keys = [key(t) for t in rd]
    miss = [k for k in ("boot", "oled", "self-check") if k not in keys]
    if "oled=present" in [t.replace("SBS ", "").split(" ")[0] for t in rd]:
        if sum(k.startswith("crc") for k in keys) < 4: miss.append("crc x4")
        if "i2cerr" not in keys: miss.append("i2cerr")
    return miss

def read(path):
    """(round, problem) for one log: the last complete boot round in the log (the image running when the capture ended, which is the flashed one
    when the flash marker is there), or (None, why) when the log has no complete round or its self-check total is short."""
    rs = rounds(lines_of(path))
    if not rs: return None, "no SBS boot line"
    done = [r for r in rs if not missing(r)]
    if not done: return None, "no complete round (last one lacks " + ", ".join(missing(rs[-1])) + ")"
    out = {}
    for t in done[-1]: out.setdefault(key(t), t)
    m = re.match(r"SBS (\d+) of (\d+)$", out["self-check"])
    if m and m.group(1) != m.group(2): return None, "self-check " + m.group(1) + " of " + m.group(2) + " failed"
    return out, None

def key(t):
    t = re.sub(r"^SBS ", "", t)
    if re.match(r"\d+ of \d+$", t): return "self-check"
    m = re.match(r"(crc frame=\d+)", t)
    if m: return m.group(1)
    return t.split("=")[0].split(" ")[0]

KIND = {"boot": "must", "oled": "must", "i2cerr": "must", "self-check": "must", "ms": "timing", "info": "info"}
def kind(k): return "must" if k.startswith("crc") else KIND.get(k, "info")

def collect(paths):
    res = [read(p) for p in paths]
    problems = [(p, why) for p, (r, why) in zip(paths, res) if r is None]
    runs = [r or {} for r, _ in res]
    keys = []
    for r in runs:
        for k in r:
            if k not in keys: keys.append(k)
    vals = {}
    for k in keys:
        seen = [r.get(k) for r in runs]
        vals[k] = seen[0] if all(s == seen[0] for s in seen) else None if any(s is None for s in seen) and len({s for s in seen if s}) <= 1 else "UNSTABLE: " + " | ".join(str(s) for s in seen)
    return runs, keys, vals, problems

def num(t, name):
    m = re.search(name + r"=(\d+)", t or ""); return int(m.group(1)) if m else None

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--st", nargs="+", required=True); ap.add_argument("--ti", nargs="+", required=True)
    a = ap.parse_args()
    sr, sk, sv, sp = collect(a.st); tr, tk, tv, tp = collect(a.ti)
    none = lambda ps, n: len(ps) == n and all(w == "no SBS boot line" for _, w in ps)
    if none(sp, len(a.st)) or none(tp, len(a.ti)):
        print("no SBS lines from", "the ST board" if none(sp, len(a.st)) else "the TI board"); return 2
    keys = sk + [k for k in tk if k not in sk]
    cut = lambda v: re.sub(r"^SBS ", "", v or "-")
    w = min(34, max(len(cut(v)) for v in list(sv.values()) + list(tv.values()) + ["-"]))
    print(f"{'line':<16}{'ST (' + str(len(a.st)) + ' runs)':<{w + 2}}{'TI (' + str(len(a.ti)) + ' runs)':<{w + 2}}verdict")
    bad = 0
    for k in keys:
        s, t = sv.get(k), tv.get(k)
        if kind(k) == "must":
            ok = s is not None and s == t and not s.startswith("UNSTABLE")
            verdict = "MATCH" if ok else "NO MATCH"
            bad += 0 if ok else 1
        elif k == "ms" and s and t and not s.startswith("UNSTABLE") and not t.startswith("UNSTABLE"):
            ms, mt = num(s, "med"), num(t, "med")
            verdict = f"timing, TI/ST median {mt / ms:.2f}" if ms and mt is not None else "timing"
        else: verdict = "info"
        print(f"{k:<16}{cut(s)[:w]:<{w + 2}}{cut(t)[:w]:<{w + 2}}{verdict}")
    for board, ps in (("ST", sp), ("TI", tp)):
        for p, why in ps: print(f"INCOMPLETE {board} log {p}: {why}")
    bad += len(sp) + len(tp)
    print(f"\n{'ALL MUST-MATCH LINES MATCH' if not bad else str(bad) + ' must-match line(s) differ or are missing, or a log has no complete round'}")
    return 1 if bad else 0

if __name__ == "__main__": sys.exit(main())
