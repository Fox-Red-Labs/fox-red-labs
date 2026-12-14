#!/usr/bin/env python3
"""Compile and LINK every ST Applications/FreeRTOS project (the middleware corpus, suite m1) for an MSPM0G3507 and an MSPM0G3519 image.
  link_apps.py --mw <folder fetch.sh filled> --out <scratch> --report <file.md> [--boards mspm0g3507,mspm0g3519] [--jobs 4] [--only substring]
Each project is built by build_rtos.sh with its own Src folder and its own Inc folder on the path, so its own FreeRTOSConfig.h is the one used.
Builds only: nothing is flashed. The report lists, per project and board, linked or the first errors."""
import argparse, concurrent.futures as cf, os, re, subprocess, sys, collections

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "..", "stm32hal_on_mspm0", "coverage"))
import middleware_suite as ms

def build(job):
    board, name, files, incs, defs, fam, v2, mw, out = job
    proj = os.path.dirname(os.path.dirname(files[0]))
    tag = ("%s-%s" % (name.replace("/", "_"), board))
    env = dict(os.environ, MW=mw, OUT=out, BOARD=board, WRAP="v2st" if v2 else "v1", CUBE={"G0": "STM32CubeG0", "F4": "STM32CubeF4", "F7": "STM32CubeF7"}[fam])
    syscfg = os.path.join(HERE, "test", "g3519.syscfg") if board == "mspm0g3519" else os.path.join(HERE, "..", "..", "stm32hal_on_mspm0", "test", "selftest.syscfg")
    cmd = ["bash", os.path.join(HERE, "build_rtos.sh"), tag, syscfg, os.path.join(proj, "Src"), "-I" + os.path.join(proj, "Inc")] + defs
    r = subprocess.run(cmd, capture_output=True, text=True, env=env)
    ok = r.returncode == 0 and "built " in r.stdout
    err = [l for l in (r.stdout + r.stderr).splitlines() if "error" in l.lower() or "undefined" in l.lower() or "unresolved" in l.lower()]
    sizes = re.findall(r"^\s*(\d+)\s+(\d+)\s+(\d+)\s+\d+\s+[0-9a-f]+\s", r.stdout, re.M)
    return board, name, ok, err[:6], sizes[-1] if sizes else None

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--mw", required=True); ap.add_argument("--out", required=True); ap.add_argument("--report", required=True)
    ap.add_argument("--boards", default="mspm0g3507,mspm0g3519"); ap.add_argument("--jobs", type=int, default=4); ap.add_argument("--only")
    a = ap.parse_args()
    sdk = subprocess.run([sys.executable, os.path.join(HERE, "..", "..", "..", "..", "tools", "frl", "toolpath.py"), "mspm0_sdk", "--path"], capture_output=True, text=True).stdout.strip()
    projs = [p for p in ms.discover(a.mw, sdk + "/kernel/freertos/Source") if p[0] == "m1" and (not a.only or a.only in p[1])]
    jobs = []
    for suite, name, fam, files, incs, defs in projs:
        v2 = any(re.search(r"osThreadNew|osKernelInitialize|cmsis_os2\.h|osMutexNew", open(f, errors="replace").read()) for f in files)
        for b in a.boards.split(","): jobs.append((b, name, files, incs, defs, fam, v2, a.mw, a.out))
    with cf.ThreadPoolExecutor(a.jobs) as ex: res = list(ex.map(build, jobs))
    L = ["# FreeRTOS applications linked for MSPM0\n"]
    for b in a.boards.split(","):
        rs = [r for r in res if r[0] == b]; n = sum(1 for r in rs if r[2])
        L.append(f"**{b}: {n} of {len(rs)} ST FreeRTOS applications link** (builds only, nothing flashed)\n")
    L.append("| Application | " + " | ".join(a.boards.split(",")) + " |\n|---|" + "---|" * len(a.boards.split(",")))
    for suite, name, *_ in projs:
        cells = []
        for b in a.boards.split(","):
            r = [x for x in res if x[0] == b and x[1] == name][0]
            cells.append("linked, text %s data %s bss %s" % r[4] if r[2] and r[4] else ("linked" if r[2] else "no: " + (r[3][0][-110:] if r[3] else "?")))
        L.append(f"| {name} | " + " | ".join(cells) + " |")
    open(a.report, "w").write("\n".join(L) + "\n"); print(L[1]); print(L[2] if len(L) > 2 else "")

if __name__ == "__main__": main()
