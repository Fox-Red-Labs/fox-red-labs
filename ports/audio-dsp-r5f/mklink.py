#!/usr/bin/env python3
"""Patch the SDK's generated linker file for the audio benchmarks. usage: mklink.py in out place kind"""
import sys, re
src, dst, place, kind = sys.argv[1:5]
t = open(src).read()
t = t.replace("--stack_size=16384", "--stack_size=0x10000").replace("--heap_size=32768", "--heap_size=0x%x" % (0x118000 if kind == "ebur" else 0x70000 if kind == "speex" else 0x28000 if kind == "rnn" else 0x10000))
t = re.sub(r"(MSRAM +: ORIGIN = 0x70080000 , LENGTH = )0x[0-9A-Fa-f]+", r"\g<1>0x150000", t)
assert "LENGTH = 0x150000" in t
if kind in ("ebur", "mix", "rnn"):
    # the loudness meter's true-peak oversampler needs about 1.1 MB of heap: use the rest of the chip's OCSRAM (up to 0x70200000) and
    # give up the three IPC shared-memory windows, which this bare-metal image does not use
    t = t.replace("LENGTH = 0x150000", "LENGTH = 0x180000")
    t = re.sub(r"    (USER_SHM_MEM|LOG_SHM_MEM|RTOS_NORTOS_IPC_SHM_MEM) +: ORIGIN[^\n]*\n", "", t)
    for n in ("USER_SHM_MEM", "LOG_SHM_MEM", "RTOS_NORTOS_IPC_SHM_MEM"): t = t.replace("} > " + n, "} > MSRAM")
    t = t.replace("--stack_size=0x10000", "--stack_size=0x4000")
# bench buffers: cached RAM or BTCM
dest = "R5F_TCMB0" if place == "tcm" else "MSRAM"
buf = "    .bss.bench_buf (NOLOAD) : {\n    } > %s , align(32)\n" % dest
t = t.replace("    .bss.user_shared_mem", buf + "    .bss.user_shared_mem", 1)
if place == "tcm":
    # hot code and the read-only tables of the transforms that fit go to ATCM (what is listed in tcm_sel.txt, one selector per line)
    sel = open(sys.argv[0].rsplit("/", 1)[0] + "/tcm_sel_%s.txt" % kind).read().split()
    blk = "    .text.bench : { %s } > R5F_TCMA , align(8)\n" % " ".join(sel)
    t = t.replace("    GROUP  :   {\n    .text.hwi", blk + "    GROUP  :   {\n    .text.hwi", 1)
open(dst, "w").write(t)
