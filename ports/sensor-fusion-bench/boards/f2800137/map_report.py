#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Size and code reports for the F2800137 build, from the linker map and nm2000.
   map_report.py <fb.map> <tag> <logs folder>      writes size-f2800137-<tag>.txt and code-f2800137-<tag>.txt
All figures on the C28x are 16-bit WORDS unless the text says bytes (1 word = 2 bytes)."""
import os, re, subprocess, sys

mapf, tag, logs = sys.argv[1:4]
out = os.path.dirname(mapf)
text = open(mapf).read()

# memory regions: name origin length used
regs = {}
for m in re.finditer(r"^\s+(\S+)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+RWIX", text, re.M):
    regs[m.group(1)] = int(m.group(4), 16)
flash = sum(v for k, v in regs.items() if k.startswith("FLASH_") or k == "BEGIN")
ram = sum(v for k, v in regs.items() if k.startswith("RAM"))

# input sections: obj, section, size
secs = []
for m in re.finditer(r"^\s+[0-9a-f]{8}\s+([0-9a-f]{8})\s+(?:(\S+)\s+: )?(\S+) \((\S+)\)$", text, re.M):
    secs.append((int(m.group(1), 16), m.group(3), m.group(4)))
ahrs_code = sum(s for s, o, n in secs if o == "FusionAhrs.obj" and n.startswith(".text"))
table = [s for s, o, n in secs if o == "fb_core.obj" and "fb_table" in n]
tbl = table[0] if table else 0

with open(os.path.join(logs, "size-f2800137-%s.txt" % tag), "w") as f:
    f.write("f2800137 sensor-fusion flash image %s. UNITS: 16-bit WORDS (1 word = 2 bytes), from the linker map.\n" % tag)
    for k, v in regs.items():
        if v:
            f.write("  region %-24s used=%d words\n" % (k, v))
    f.write("flash_words=%d flash_bytes=%d | ram_words=%d (incl. 768-word stack and the 88-word ramfunc copy) | "
            "FusionAhrs_code_words=%d (%d bytes) | fb_table_words=%d (%d bytes)\n"
            % (flash, flash * 2, ram, ahrs_code, ahrs_code * 2, tbl, tbl * 2))

# code report
cgt_nm = os.path.join(os.environ.get("CGT_BIN", ""), "nm2000")
out_file = os.path.join(out, "fb.out")
nm = subprocess.run([cgt_nm if os.path.exists(cgt_nm) else "nm2000", "-n", out_file], capture_output=True, text=True).stdout.split("\n")
syms = []
for l in nm:
    p = l.split()
    if len(p) == 3 and not p[2].startswith(("$", ".")) and p[1] in "tT":
        syms.append((int(p[0], 16), p[2]))
rng = re.search(r"([0-9a-f]{8})\s+([0-9a-f]{8})\s+FusionAhrs\.obj \(\.text\)", text)
a0, asz = int(rng.group(1), 16), int(rng.group(2), 16)
with open(os.path.join(logs, "code-f2800137-%s.txt" % tag), "w") as f:
    f.write("f2800137 %s. UNITS: 16-bit WORDS. Function size = distance to the next function symbol (includes padding).\n" % tag)
    f.write("Fusion functions in the image (FusionAhrs.obj .text is %d words in all; static helpers are inlined into these):\n" % asz)
    inr = [(a, n) for a, n in syms if a0 <= a < a0 + asz]
    for i, (a, n) in enumerate(inr):
        end = inr[i + 1][0] if i + 1 < len(inr) else a0 + asz
        f.write("  %-34s %5d\n" % (n, end - a))
    f.write("fb_core.obj code=%d  fb_main.obj code=%d  port.obj code=%d\n" % tuple(
        sum(s for s, o, n in secs if o == ob and n.startswith(".text")) for ob in ("fb_core.obj", "fb_main.obj", "port.obj")))
    f.write("Run-time library routines linked (words of code):\n")
    lib = []
    for m in re.finditer(r"^\s+[0-9a-f]{8}\s+([0-9a-f]{8})\s+(?:rts2800_fpu32_eabi\.lib)?\s*:?\s*(\S+\.c\.obj|\S+\.asm\.obj) \((\.text\S*)\)\s*$", text, re.M):
        lib.append((m.group(2), int(m.group(1), 16)))
    for n, s in lib:
        kind = "SOFT-FLOAT" if re.match(r"f[sd]_", n) else ""
        f.write("  %-32s %5d  %s\n" % (n, s, kind))
