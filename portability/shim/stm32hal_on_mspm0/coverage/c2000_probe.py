#!/usr/bin/env python3
"""What fails first when ST corpus files meet the C2000 compiler (C28x, TMS320F2800137).

  python3 c2000_probe.py --corpus <dir> --fwd <fwd folder of a names-only run> --out <scratch> --json c2000.json [--jobs 6]

C28x has CHAR_BIT 16: char, short and int are all 16 bits, sizeof(uint16_t) is 1, and the compiler's stdint.h has no
uint8_t or int8_t. Two compiles per file, both with the generated name and type headers only (no layer functions exist):
  strict   the headers as the compiler ships them
  widened  the same with `uint8_t` and `int8_t` typedef'd to a 16-bit char (a stand-in that makes ST's code parse; every
           byte buffer then holds one byte per 16-bit word, so a wire or flash format built from bytes is NOT the same)
Reports, per mode, files that compile and the first error of each file that does not. Counts are compile-only.
"""
import argparse, collections, concurrent.futures as cf, json, os, re, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_coverage as rc

ERR = re.compile(r'^"([^"]+)", line (\d+): (?:fatal )?error(?: #\d+)?(?:-D)?: (.*)$')

def norm(msg):
    for rx, tag in ((r'identifier "([^"]+)" is undefined', "undefined identifier"), (r'cannot open source file "([^"]+)"', "missing header"),
                    (r'expected a "([^"]+)"', "syntax"), (r'(?:no|has no) member "?([^"]+)"?', "field"), (r'type name "([^"]+)"', "type")):
        m = re.search(rx, msg)
        if m: return tag + " " + m.group(1) if tag in ("undefined identifier", "missing header") else tag
    return msg[:70]

def one(job):
    cc, f, incs, defs, fwd, pre, mode, out = job
    obj = os.path.join(out, "o", mode, os.path.relpath(f, "/").replace("/", "__") + ".obj"); os.makedirs(os.path.dirname(obj), exist_ok=True)
    cmd = [cc + "/bin/cl2000", "-v28", "-ml", "-mt", "--float_support=fpu32", "--silicon_version=28", "-q", "--diag_suppress=225,255", "--include_path=" + cc + "/include",
           "--preinclude=" + pre, *defs, "--include_path=" + os.path.dirname(f), *["--include_path=" + i for i in incs], "--include_path=" + fwd,
           "--include_path=" + os.path.join(HERE, "adapt", "names-only", "inc"), "--include_path=" + rc.LAYER, "-c", f, "--output_file=" + obj]
    r = subprocess.run(cmd, capture_output=True, text=True)
    errs = [m.group(3) for m in map(ERR.match, (r.stdout + r.stderr).splitlines()) if m]
    return {"file": f, "ok": r.returncode == 0 and not errs, "first": norm(errs[0]) if errs else None, "n": len(errs)}

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--corpus", required=True); ap.add_argument("--fwd", required=True); ap.add_argument("--out", required=True)
    ap.add_argument("--json", required=True); ap.add_argument("--jobs", type=int, default=6)
    a = ap.parse_args()
    cc = rc.tool_path("c2000_cgt")
    os.makedirs(a.out, exist_ok=True)
    pre = {}
    base = open(os.path.join(rc.LAYER, "coverage", "adapt", "names-only", "fr_names_only.h")).read().replace("#ifdef FR_NAMES_TI_DRIVERS", "#if 0")
    for mode, extra in (("strict", ""), ("widened", "#include <stdint.h>\ntypedef unsigned char uint8_t;\ntypedef signed char int8_t;\n")):
        p = os.path.join(a.out, "pre-%s.h" % mode)
        open(p, "w").write(extra + '#include "' + os.path.join(rc.LAYER, "coverage", "adapt", "names-only", "fr_names_only_types.h") + '"\n' + base.replace('#include "fr_names_only_types.h"', ""))
        pre[mode] = p
    jobs = []
    for suite, name, fam, files, incs, defs in rc.discover(a.corpus):
        fwd = os.path.join(a.fwd, name.replace("/", "__"))
        for f in files:
            for mode in ("strict", "widened"): jobs.append((cc, f, incs, defs, fwd, pre[mode], mode, a.out))
    t0 = time.time()
    with cf.ThreadPoolExecutor(a.jobs) as ex: res = list(ex.map(one, jobs))
    wall = round(time.time() - t0)
    out = {"wall_s": wall, "compiler": os.path.basename(cc)}
    for mode in ("strict", "widened"):
        rs = [r for r, j in zip(res, jobs) if j[6] == mode]
        out[mode] = {"files": len(rs), "compile": sum(r["ok"] for r in rs), "first_errors": collections.Counter(r["first"] for r in rs if not r["ok"]).most_common(12)}
    json.dump(out, open(a.json, "w"), indent=1)
    print(json.dumps(out, indent=1))

if __name__ == "__main__":
    main()
