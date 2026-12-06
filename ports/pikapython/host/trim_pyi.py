#!/usr/bin/env python3
"""Make the trimmed interface files in board/pyi/ from upstream's lib/PikaStdLib/*.pyi: keep only the listed functions and classes.
The generated binding (and so the flash) holds one wrapper per function and method that stays listed. usage: trim_pyi.py <upstream lib dir> <out dir>"""
import re, sys, os
MINIMAL = os.environ.get("PYI_MINIMAL") == "1"   # ablation: the smallest interface that still links (measurement only)
src, out = sys.argv[1], sys.argv[2]
KEEP_FUNCS = {"int","bool","float","str","iter","range","print","__setitem__","__getitem__","type","isinstance","len","list","dict","tuple","hex","ord","chr","abs","max","min"}
KEEP_CLASSES = {"RangeObj","StringObj","object","BaseException","Exception","ZeroDivisionError","ValueError","IndexError","KeyError","TypeError","StopIteration","MemoryError"}
DATA_CLASSES = {"Tuple","List","Dict","dict_keys","dict_items","String"}
def blocks(text):
    """split into top-level blocks: header, then one block per def/class (with its indented body and decorators)"""
    lines = text.split("\n"); res = []; cur = []
    for l in lines:
        if re.match(r"^(def|class|@)", l) and not (cur and cur[-1].startswith("@") and not l.startswith(("def","class"))):
            if cur and not cur[-1].startswith("@"): res.append(cur); cur = []
        cur.append(l)
    if cur: res.append(cur)
    return res
def name(b):
    for l in b:
        m = re.match(r"^(def|class)\s+(\w+)", l)
        if m: return m.group(1), m.group(2)
    return None, None
def filt(fn, keep_f, keep_c):
    t = open(os.path.join(src, fn)).read()
    o = []
    for b in blocks(t):
        k, n = name(b)
        if k is None or (k == "def" and n in keep_f) or (k == "class" and n in keep_c):
            txt = "\n".join(b).rstrip() + "\n\n"
            if k == "class" and fn == "builtins.pyi":     # a parent class that was cut becomes Exception
                txt = re.sub(r"^class (\w+)\((\w+)\):", lambda m: m.group(0) if m.group(2) in keep_c else f"class {m.group(1)}(Exception):", txt, flags=re.M)
            o.append(txt)
    open(os.path.join(out, fn), "w").write("".join(o).rstrip() + "\n")
if MINIMAL:
    KEEP_FUNCS = {"print","int","str","len","range","iter","__setitem__","__getitem__","type"}
    KEEP_CLASSES = {"RangeObj","StringObj","object","BaseException","Exception"}
    DATA_CLASSES = {"Tuple","List","Dict","dict_keys","String"}
os.makedirs(out, exist_ok=True)
if os.environ.get("PYI_FULL") == "1":      # upstream's whole interface, for the size table only
    import shutil
    for fn in ("builtins.pyi", "PikaStdData.pyi", "PikaStdLib.pyi", "PikaDebug.pyi", "PikaStdTask.pyi"): shutil.copy(os.path.join(src, fn), out)
    sys.exit(0)
filt("builtins.pyi", KEEP_FUNCS, KEEP_CLASSES)
filt("PikaStdData.pyi", set(), DATA_CLASSES)
# PikaStdLib.pyi: MemChecker and REPL.setEcho
filt("PikaStdLib.pyi", set(), {"SysObj"} if os.environ.get("BC") == "1" else {"MemChecker","SysObj","REPL"})   # bytecode build: no REPL state, no MemChecker
