#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Host check of the two target files; reads them as text, needs only Python 3.

Usage: check_targets.py <targets dir>
Checks, per file: every programmable (Nvm) region lies inside one algorithm's
address range; no Nvm region touches NONMAIN, boot configuration, factory or
data-flash ranges; no algorithm for those areas; no pc_erase_all; the SPDX line
and the TI notice are present. Exit 1 on any failure.
"""
import re, sys, pathlib

# Ranges that must never be programmable (start, end), from the pack's pdsc
# MSPM33 NONMAIN is 2 kB at 0x80101800 in the pack and 8 kB from 0x80100000 in the lab's
# board notes (README, "What is not proven"); both extents are protected here.
FORBIDDEN = {
    "MSPM33C321A_Series.yaml": [(0x80000000, 0x80008000), (0x90000000, 0x90008000),
        (0x80100000, 0x80102000), (0x90100000, 0x90102000), (0x80110000, 0x80112000),
        (0x80113800, 0x80114000), (0x90113800, 0x90114000)],
    # FACTORY / DATA window from the TRM (SPRUJF2B Table 13-3); the pack lists none
    "AM13E230X_Series.yaml": [(0x60100000, 0x60102000), (0x60110000, 0x60120000)],
}
EXPECT_NVM = {
    "MSPM33C321A_Series.yaml": {(0x0, 0x100000), (0x10000000, 0x10100000)},
    "AM13E230X_Series.yaml": {(0x0, 0x40000), (0x40000, 0x80000)},
}

def parse(text):
    head, algos = text.split("\nflash_algorithms:\n", 1)
    nvm = []
    for blk in re.split(r"(?m)^  - !", head)[1:]:
        if blk.startswith("Nvm"):
            s = int(re.search(r"start: (0x[0-9a-f]+)", blk).group(1), 16)
            e = int(re.search(r"end: (0x[0-9a-f]+)", blk).group(1), 16)
            nvm.append((s, e))
    alg = []
    for blk in re.split(r"(?m)^(?=- name: )", algos):
        if blk.startswith("- name:"):
            s = int(re.search(r"start: (0x[0-9a-f]+)", blk).group(1), 16)
            e = int(re.search(r"end: (0x[0-9a-f]+)", blk).group(1), 16)
            alg.append((re.match(r"- name: (\S+)", blk).group(1), s, e, "pc_erase_all" in blk))
    return nvm, alg

fails = 0
def ok(cond, msg):
    global fails
    print(("PASS " if cond else "FAIL ") + msg)
    fails += 0 if cond else 1

d = pathlib.Path(sys.argv[1])
for name, forb in FORBIDDEN.items():
    t = (d / name).read_text()
    nvm, alg = parse(t)
    ok(t.startswith("# SPDX-License-Identifier: BSD-3-Clause"), f"{name}: SPDX line first")
    ok("Texas Instruments Incorporated" in t and "LICENSE-TI-PACK.txt" in t, f"{name}: TI notice present")
    ok(set(nvm) == EXPECT_NVM[name], f"{name}: Nvm regions are exactly the main flash {sorted(map(hex, (a for a, _ in nvm)))}")
    for s, e in nvm:
        ok(any(a[1] <= s and e <= a[2] for a in alg), f"{name}: Nvm {s:#x}..{e:#x} inside an algorithm range")
        for fs, fe in forb:
            ok(e <= fs or s >= fe, f"{name}: Nvm {s:#x}..{e:#x} clear of protected {fs:#x}..{fe:#x}")
    for n, s, e, erase_all in alg:
        ok(not any(not (e <= fs or s >= fe) for fs, fe in forb), f"{name}: algorithm {n} {s:#x}..{e:#x} touches no protected range")
        ok(not erase_all, f"{name}: algorithm {n} has no pc_erase_all")
print("RESULT", "OK" if fails == 0 else f"{fails} FAILED")
sys.exit(1 if fails else 0)
