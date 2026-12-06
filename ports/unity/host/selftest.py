#!/usr/bin/env python3
"""Run Unity's own self-test files on the chip, in pieces that fit, and compare each piece with the Mac.

  selftest.py --out <scratch> --port /dev/cu.usbmodem<serial>1 --probe <serial> --log-dir logs [--files strings,memory,...] [--runs 3] [--build-only]

For each upstream file third-party/unity/test/tests/test_unity_<name>.c:
  1. build the whole file once into a pretend 256 kB flash to learn its size, and choose how many tests fit 16 kB;
  2. build pieces of that many tests (host/gen_runner.py --first/--count), shrinking a piece that does not link;
  3. flash each piece, run it --runs times against the Mac build of the same piece (host/run_suite.py);
  4. add up Tests, Failures and Ignored over the pieces and compare with the Mac running the whole file.
The Mac build forces the chip's 32-bit widths (unity_config.h), so tests about pointer width or structure size can differ
on the Mac; those lines are listed, not hidden. Run it with a Python that has pyserial.
"""
import argparse, json, os, re, subprocess, sys, time
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO = os.path.dirname(os.path.dirname(HERE))
ST_DIR = os.path.join(REPO, "third-party", "unity", "test", "tests")
RUNG = {"core": "lean", "integers": "lean", "strings": "lean", "memory": "lean", "arrays": "lean",
        "floats": "default", "doubles": "double", "integers_64": "int64"}

ap = argparse.ArgumentParser()
ap.add_argument("--out", required=True); ap.add_argument("--port", required=True); ap.add_argument("--probe", required=True)
ap.add_argument("--log-dir", required=True); ap.add_argument("--files", default="strings,memory,core,integers,arrays")
ap.add_argument("--runs", type=int, default=3); ap.add_argument("--build-only", action="store_true")
ap.add_argument("--start-piece", type=int, default=0)
a = ap.parse_args()
os.makedirs(a.log_dir, exist_ok=True)
SUM = re.compile(r"(\d+) Tests (\d+) Failures (\d+) Ignored")

def sh(cmd, env=None, check=False):
    e = dict(os.environ, **(env or {}))
    r = subprocess.run(cmd, shell=True, capture_output=True, text=True, env=e)
    if check and r.returncode: raise SystemExit(f"failed: {cmd}\n{r.stdout[-800:]}\n{r.stderr[-800:]}")
    return r

def build(name, suite, rung, gen, big=False):
    env = dict(OUT=a.out, NAME=name, SUITE=suite, SUITE_DIR=ST_DIR, RUNG=rung, GEN_ARGS=gen, EXTRA="-DFRL_SELFTEST")
    if big: env["BIGFLASH"] = "1"
    return sh(f"bash {HERE}/build.sh", env)

def mac(name, suite, rung, gen):
    env = dict(OUT=a.out, NAME=name, SUITE=suite, SUITE_DIR=ST_DIR, RUNG=rung, GEN_ARGS=gen, EXTRA="-DFRL_SELFTEST")
    sh(f"bash {HERE}/build_mac.sh", env, check=True)
    out = subprocess.run([os.path.join(a.out, name + "-mac", "unity_mac")], capture_output=True, text=True, cwd=os.path.join(a.out, name + "-mac")).stdout
    return out

def flashed_text(name): return open(os.path.join(a.out, name, "size.txt")).read()
def total_flash(name):
    t = open(os.path.join(a.out, name, "size.txt")).read().split("\n")[1].split()
    return int(t[0]) + int(t[1])

report = []
for f in a.files.split(","):
    suite, rung = f"test_unity_{f}", RUNG[f]
    n_total = int(subprocess.run(["python3", f"{HERE}/host/gen_runner.py", f"{suite}.c", "/dev/null", "--list", f"--defs={subprocess.run(['bash', HERE + '/rungs.sh', rung], capture_output=True, text=True).stdout.strip()}"],
                                 capture_output=True, text=True, cwd=ST_DIR).stdout.count("\n"))
    whole = mac(f"st-{f}-whole", suite, rung, "")
    mw = SUM.search(whole)
    print(f"== {f}: {n_total} tests, rung {rung}; Mac whole file: {mw.group(0) if mw else '?'}", flush=True)
    r = build(f"st-{f}-big", suite, rung, "", big=True)
    if r.returncode: print("   whole file did not build even without a flash limit:", r.stdout[-300:], r.stderr[-300:]); report.append((f, n_total, "no build")); continue
    big = total_flash(f"st-{f}-big")
    base = total_flash("min-lean-Os") if os.path.exists(os.path.join(a.out, "min-lean-Os")) else 3500
    per = max(1.0, (big - base) / max(1, n_total))
    n = max(4, int((16384 - 3600 - 5000) / per))     # the framework with every assertion in use costs about 5 kB over the base
    print(f"   whole file {big} bytes of flash if there were room; {per:.0f} bytes per test; first piece size {n}", flush=True)
    pieces = []; s = 0; k = 0
    while s < n_total:
        size = n
        while True:
            name = f"st-{f}-{s}"
            r = build(name, suite, rung, f"--first {s} --count {size}")
            if r.returncode == 0: break
            size = int(size * 0.7)
            if size < 2: break
        if r.returncode: print(f"   piece at {s}: does not fit even at 2 tests"); s += 1; pieces.append((s, 0, "no fit")); continue
        pieces.append((s, size, name)); print(f"   piece {len(pieces) - 1}: tests {s}..{s + size - 1}, {total_flash(name)} bytes", flush=True)
        s += size
    if a.build_only: report.append((f, n_total, len(pieces))); continue
    tot = [0, 0, 0]; mtot = [0, 0, 0]; diffs = []
    for idx, (s, size, name) in enumerate(pieces):
        if size == 0 or idx < a.start_piece: continue
        mac_out = mac(name, suite, rung, f"--first {s} --count {size}")
        ms = SUM.search(mac_out); mc = [int(x) for x in ms.groups()]
        img = os.path.join(a.out, name, "unity.out")
        r = sh(f"python3 {REPO}/tools/preflight_image.py mspm0c1104 {img}")
        if "SAFE" not in r.stdout: print("   preflight did not say SAFE:", r.stdout[-200:]); break
        r = sh(f"python3 {REPO}/tools/frl/frl.py flash --board mspm0c1104 --image {img} --probe {a.probe}")
        if r.returncode: print("   flash failed:", r.stdout[-300:], r.stderr[-300:]); break
        logd = os.path.join(a.out, "runlogs", name); os.makedirs(logd, exist_ok=True)
        r = sh(f"{sys.executable} {HERE}/host/run_suite.py --port {a.port} --mac {os.path.join(a.out, name + '-mac', 'unity_mac')} --log-dir {logd} --tag {name} --runs {a.runs}")
        line = [l for l in r.stdout.split("\n") if l.startswith("run ")]
        print(f"   piece {idx}: Mac {mc}; " + " | ".join(l[:70] for l in line) + f"  -> {r.stdout.strip().split(chr(10))[-1]}", flush=True)
        bad = [l for l in r.stdout.split("\n") if "FAILED CHECK" in l]
        diffs += [f"piece {idx}: {b[:300]}" for b in bad]
        bs = SUM.search(open(os.path.join(logd, f"{name}-run1-board.txt")).read())
        if bs:
            for i in range(3): tot[i] += int(bs.group(i + 1)); mtot[i] += mc[i]
        # keep run 1 of every piece as the file's transcript
        with open(os.path.join(a.log_dir, f"selftest-{f}-run1-board.txt"), "a" if idx else "w") as fo:
            fo.write(f"##### piece {idx}: tests {s}..{s + size - 1}\n"); fo.write(open(os.path.join(logd, f"{name}-run1-board.txt")).read())
    print(f"   {f}: chip pieces add up to Tests {tot[0]} Failures {tot[1]} Ignored {tot[2]}; Mac pieces {mtot}; Mac whole file {mw.groups() if mw else '?'}", flush=True)
    report.append((f, n_total, len(pieces), tot, mtot, diffs))
json.dump(report, open(os.path.join(a.log_dir, "selftest-report.json"), "w"), indent=1)
