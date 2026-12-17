#!/usr/bin/env python3
"""List, per function of the liquid-dsp object files, the calls to soft double-precision runtime routines and to double libm.
  host/softdouble_scan.py <out folder with o/> <folder of tiarmobjdump>   (reads the objects only; never touches a board)
Prints one line per function: name, soft-double call count, distinct routines. Then the float libm calls, for contrast."""
import re, subprocess, sys, glob, os, collections
out, tools = sys.argv[1], sys.argv[2]
SOFT = re.compile(r"^(__aeabi_(d|f2d|i2d|ui2d|l2d|ul2d)\w*|__(add|sub|mul|div|neg|cmp|eq|ne|lt|le|gt|ge|unord)df[23]|__extendsfdf2|__truncdfsf2|__floats?idf|__floatunsidf|__fixdfsi|__fixunsdfsi|__aeabi_idiv\w*XX)$")
DLIBM = re.compile(r"^(sin|cos|tan|atan|atan2|asin|acos|exp|exp2|expm1|log|log10|log2|log1p|pow|sqrt|cbrt|floor|ceil|fabs|round|fmod|ldexp|frexp|hypot|lgamma|tgamma|erf|erfc|sinh|cosh|tanh|cabs|cexp|carg|csqrt|modf|trunc|rint|lround)$")
FLIBM = re.compile(r"^(sin|cos|tan|atan|atan2|exp|log|log10|log2|pow|sqrt|floor|ceil|fabs|round|fmod|ldexp|frexp|hypot|lgamma|tgamma|sinh|cosh|cabs|cexp|sincos)f$")
rows = []
for o in sorted(glob.glob(os.path.join(out, "o", "*.o"))):
    txt = subprocess.run([os.path.join(tools, "tiarmobjdump"), "-dr", o], capture_output=True, text=True).stdout
    fn = None; calls = collections.defaultdict(list)
    for ln in txt.splitlines():
        m = re.match(r"^[0-9a-f]{8} <(.+)>:$", ln)
        if m: fn = m.group(1); continue
        m = re.search(r"R_ARM_THM_(CALL|JUMP24|JUMP19)\s+(\S+)", ln)
        if m and fn: calls[fn].append(m.group(2))
    for f, c in calls.items():
        rows.append((os.path.basename(o), f, c))
def show(title, pat):
    print("== " + title)
    for o, f, c in rows:
        hit = collections.Counter(x for x in c if pat.match(x))
        if hit: print("%-34s %-34s %s" % (o.replace(".c.o", "").replace("src_", "")[:34], f, " ".join("%s x%d" % kv for kv in sorted(hit.items()))))
show("soft double runtime (call sites per function, object code of liquid-dsp and the test file)", SOFT)
show("double libm (call sites per function)", DLIBM)
show("float libm (call sites per function), for contrast", FLIBM)
