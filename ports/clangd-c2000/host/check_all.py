#!/usr/bin/env python3
"""Run every entry of a compile_commands.json through clang and count files with 0 errors.  check_all.py <compile_commands.json> [--no-shim] [log]"""
import json, subprocess, sys
cc = json.load(open(sys.argv[1])); noshim = "--no-shim" in sys.argv
rest = [x for x in sys.argv[2:] if x != "--no-shim"]
ok = 0; bad = []
for e in cc:
    args = list(e["arguments"])
    if noshim:
        i = args.index("-include"); del args[i:i+2]
    r = subprocess.run(args, cwd=e["directory"], capture_output=True, text=True)
    errs = [l for l in r.stderr.splitlines() if " error:" in l]
    if not errs: ok += 1
    else: bad.append((e["file"], len(errs), errs[0]))
lines = ["files=%d clean=%d with_errors=%d" % (len(cc), ok, len(bad))]
for f, n, first in bad: lines.append("%s errors=%d first: %s" % (f.split("fox-red-labs/")[-1], n, first.split("error:")[-1].strip()))
txt = "\n".join(lines); print(txt[:3000])
if rest: open(rest[0], "w").write(txt + "\n")
