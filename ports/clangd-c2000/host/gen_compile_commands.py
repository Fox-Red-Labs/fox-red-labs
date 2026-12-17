#!/usr/bin/env python3
"""Write compile_commands.json for C28x code so clangd on a Mac can read it.
   gen_compile_commands.py [-o compile_commands.json] [--c2000ware <folder>] [--root <repo root>] <dir or .c file> ...
Each .c file gets: host clang, -fsyntax-only, the force-included shim (host/c28_shim.h), the C2000Ware F280013x include paths, its own folder
and the repo's third-party folders. The output file holds absolute paths (the repo root, the C2000Ware folder and the shim), so do not commit it.
The repo root comes from --root (default: the current folder) and the C2000Ware folder from --c2000ware or the C2000WARE environment variable."""
import argparse, json, os, re, sys
ap = argparse.ArgumentParser()
ap.add_argument("paths", nargs="+"); ap.add_argument("-o", default="compile_commands.json")
ap.add_argument("--c2000ware", default=os.environ.get("C2000WARE", "/Applications/ti/c2000ware_core_26_02_00_00"))
ap.add_argument("-I", dest="extra_inc", action="append", default=[], help="extra include folder for every file (repeatable)")
ap.add_argument("--root", default=os.getcwd())
a = ap.parse_args()
root = os.path.abspath(a.root); here = os.path.dirname(os.path.abspath(__file__)); shim = os.path.join(here, "c28_shim.h")
cw = a.c2000ware
inc = [cw, cw + "/device_support/f280013x/common/include", cw + "/driverlib/f280013x/driverlib"]
defs = ["-DCPU1", "-D_LAUNCHXL_F2800137", "-DF280013x=1", "-DUSE_PLL_SRC_XTAL", "-DRAM"]
# header name -> first folder that holds it, for headers that live in third-party code or other ports
idx = {}
for base in [os.path.join(root, "third-party"), os.path.join(root, "portability"), os.path.join(root, "c2000-launchpad", "bench", "driver-tests")]:
    for d, _, fs in os.walk(base):
        if "/." in d: continue
        for f in fs:
            if f.endswith(".h"): idx.setdefault(f, d)
INC = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)   # quoted includes only; <...> headers stay with the compiler
files = []
for p in a.paths:
    p = os.path.abspath(p)
    if os.path.isdir(p):
        for d, _, fs in os.walk(p):
            files += [os.path.join(d, f) for f in sorted(fs) if f.endswith(".c")]
    else: files.append(p)
out = []
for f in sorted(set(files)):
    d = os.path.dirname(f)
    args = ["clang", "-fsyntax-only", "-std=gnu11", "-Wno-unknown-pragmas", "-Wno-unused-function", "-Wno-int-to-pointer-cast", "-Wno-pointer-to-int-cast", "-include", shim] + defs
    extra = []
    for h in INC.findall(open(f, errors="replace").read()):
        b = os.path.basename(h)
        if b in idx and not os.path.exists(os.path.join(d, h)) and not os.path.exists(os.path.join(os.path.dirname(d), h)):
            x = idx[b][:-len(os.path.dirname(h))].rstrip("/") if os.path.dirname(h) and idx[b].endswith(os.path.dirname(h)) else idx[b]
            if x not in extra: extra.append(x)
    for i in inc + [d, os.path.dirname(d)] + extra + [os.path.abspath(x) for x in a.extra_inc]: args += ["-I" + i]
    args.append(f)
    out.append({"directory": root, "file": f, "arguments": args})
json.dump(out, open(a.o, "w"), indent=1)
print("wrote %s: %d files" % (os.path.relpath(a.o), len(out)))
