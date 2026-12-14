#!/usr/bin/env python3
"""Reads a console log of test/selftest_clock.c and prints the PASS, FAIL and SKIP counts of the first complete run (BOOT line to DONE line).
  check_clock.py <log> [<log>...]       exit 1 if any log has a FAIL or no complete run"""
import re, sys
rc = 0
for path in sys.argv[1:]:
    lines = [re.sub(r"^\[\s*[\d.]+\]\s*", "", l.rstrip("\n")) for l in open(path, errors="replace")]
    run, inside, done = [], False, False
    for l in lines:
        if "BOOT stm32-hal-clock" in l: inside, run = True, []
        elif inside and l.startswith("DONE"): done = True; break
        elif inside: run.append(l)
    rows = [l for l in run if re.match(r"C\d+ \S+ (PASS|FAIL|SKIP) ", l)]
    n = {k: sum(1 for l in rows if l.split(None, 3)[2] == k) for k in ("PASS", "FAIL", "SKIP")}
    print(f"{path}: {n['PASS']} PASS, {n['FAIL']} FAIL, {n['SKIP']} SKIP" + ("" if done else "  (no DONE line: incomplete run)"))
    for l in rows:
        if l.split(None, 3)[2] == "FAIL": print("   ", l)
    if n["FAIL"] or not done: rc = 1
sys.exit(rc)
