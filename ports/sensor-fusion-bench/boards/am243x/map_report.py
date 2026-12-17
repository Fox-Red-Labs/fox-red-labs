#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Size and code reports for the LP-AM243 R5F build, from the linker map and tiarmsize.
   map_report.py <fb.map> <tag> <logs folder>      writes size-am243x-<tag>.txt and code-am243x-<tag>.txt
All figures are BYTES."""
import os, re, subprocess, sys

mapf, tag, logs = sys.argv[1:4]
out = os.path.dirname(mapf)
text = open(mapf).read()
size_tool = os.path.join(os.environ.get("CG_BIN", ""), "tiarmsize")
secs = {}
for l in subprocess.run([size_tool if os.path.exists(size_tool) else "tiarmsize", "-A", os.path.join(out, "fb.out")],
                        capture_output=True, text=True).stdout.split("\n"):
    p = l.split()
    if len(p) == 3 and p[1].isdigit():
        secs[p[0]] = int(p[1])
loaded = sum(v for k, v in secs.items() if k == ".vectors" or k.startswith(".text") or k.startswith(".rodata") or k == ".data" or k.startswith(".ARM.ex"))
bss = secs.get(".bss", 0)
heap = secs.get(".sysmem", 0)
stacks = sum(v for k, v in secs.items() if k.endswith("stack"))
ram = secs.get(".data", 0) + bss + heap + stacks

# input sections of the map: size, library, object, section (the library name is printed on the first member line only)
items = []
lib = None
for l in text.split("\n"):
    m = re.match(r"^\s+[0-9a-f]{8}\s+([0-9a-f]{8})\s+(.*)$", l)
    if not m:
        continue
    size, rest = int(m.group(1), 16), m.group(2)
    mm = re.match(r"^(\S+)\s+: (\S+) \((\S+)\)\s*$", rest)
    if mm:
        lib, obj, sec = mm.groups()
    else:
        mm = re.match(r"^: (\S+) \((\S+)\)\s*$", rest.strip()) or re.match(r"^(\S+) \((\S+)\)\s*$", rest.strip())
        if not mm:
            continue
        if rest.strip().startswith(":"):
            obj, sec = mm.groups()
        else:
            lib = None
            obj, sec = mm.groups()
    items.append((size, lib, obj, sec))
ahrs = [(s, sec) for s, lb, o, sec in items if o == "FusionAhrs.obj" and sec.startswith(".text")]
ahrs_code = sum(s for s, _ in ahrs)
tbl = sum(s for s, lb, o, sec in items if o == "fb_core.obj" and sec.startswith(".rodata") and "fb_table" in sec)

with open(os.path.join(logs, "size-am243x-%s.txt" % tag), "w") as f:
    f.write("am243x (R5F, Thumb, RAM image) sensor-fusion %s. UNITS: bytes, from tiarmsize -A and the linker map.\n" % tag)
    for k in (".vectors", ".text", ".rodata", ".data", ".bss", ".sysmem", ".stack"):
        if k in secs:
            f.write("  %-10s %7d\n" % (k, secs[k]))
    f.write("  other .text.* (hwi, cache, mpu, boot) and the small exception stacks are inside the totals below\n")
    f.write("image_loaded_bytes=%d | ram_bytes=%d (data+bss+heap %d+stacks %d, heap and stacks are the SDK's reserved sizes) | "
            "FusionAhrs_code_bytes=%d | fb_table_bytes=%d\n" % (loaded, ram, heap, stacks, ahrs_code, tbl))

with open(os.path.join(logs, "code-am243x-%s.txt" % tag), "w") as f:
    f.write("am243x %s. UNITS: bytes. Sizes are the linker's input-section sizes (each function is its own section).\n" % tag)
    f.write("Fusion functions in the image (%d bytes of code in all):\n" % ahrs_code)
    for s, sec in sorted(ahrs, key=lambda x: -x[0]):
        f.write("  %-40s %6d\n" % (sec[6:], s))
    for ob in ("fb_core.obj", "fb_main.obj", "port.obj"):
        f.write("%s code=%d\n" % (ob, sum(s for s, lb, o, sec in items if o == ob and sec.startswith(".text"))))
    f.write("Run-time library routines from libc.a and libclang_rt.builtins.a (bytes); SOFT-FLOAT = software floating-point arithmetic:\n")
    soft = re.compile(r"(addsf|subsf|mulsf|divsf|adddf|subdf|muldf|divdf|cmpsf|cmpdf|fixsf|fixdf|floatsi|floatun|extendsf|truncdf|aeabi_[fd](add|sub|mul|div|cmp|2|i2|ui2|l2|ul2)|fp_)", re.I)
    n = 0
    for s, lb, o, sec in items:
        if lb and ("libc.a" in lb or "libclang_rt" in lb) and sec.startswith(".text") and re.search(r"(sin|cos|atan|asin|sqrt|pow|fabs|floor|scalbn|kernel|rem_pio|copysign|fmod|aeabi_[fd]|sf|df|fp)", o + sec):
            tag2 = "SOFT-FLOAT" if soft.search(o + sec) else ""
            f.write("  %-48s %6d  %s\n" % (lb.split(".")[0] + ": " + sec, s, tag2))
            n += 1
    if not n:
        f.write("  none\n")
