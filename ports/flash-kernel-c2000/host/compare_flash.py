#!/usr/bin/env python3
"""Compare a flash read-back (taken through the probe) with the flash the update should have produced.
  python3 host/compare_flash.py <before.bin> <after.bin> <boot table .txt> [--mode update|none]
Model: `before` with the sectors the host erased set to 0xFF, then the image words written. Prints equal / the differing words and exit 0 / 1.
--mode none compares before and after as they are (a run that must not change the flash)."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fkhost
before, after, table = [open(p, "rb").read() if i < 2 else p for i, p in enumerate(sys.argv[1:4])]
bt = fkhost.parse_boot_table(table)
low, grp, erased = fkhost.erase_masks(fkhost.sectors_of(bt))
exp = fkhost.expected_flash(before, bt, erased) if "--mode" not in sys.argv or sys.argv[sys.argv.index("--mode") + 1] == "update" else before
bad = [i for i in range(0, len(exp), 2) if exp[i:i + 2] != after[i:i + 2]]
print("compared %d words (%d bytes); %d image words in %d blocks; sectors erased %s; differing words: %d" % (len(exp) // 2, len(exp), sum(b[1] for b in bt["blocks"]), len(bt["blocks"]), erased, len(bad)))
for i in bad[:10]:
    print("  word 0x%X: expected %s, read %s" % (0x80000 + i // 2, exp[i:i + 2][::-1].hex(), after[i:i + 2][::-1].hex()))
sys.exit(0 if not bad else 1)
