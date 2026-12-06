#!/usr/bin/env python3
"""Run the compiled test programs on the LP-MSPM0L1306 and check each against CPython.
  python3 ports/pikapython/host/bc_run.py --port /dev/cu.usbmodem<probe serial>1 \
        --probe <probe serial> --runs 3 --log ports/pikapython/out-run/run.txt
Each run resets the board (OpenOCD, that probe only), reads the @@READY line, then sends one module name per line and reads
the program's output up to the board's @@END line. The expected output is what CPython prints for the same source
(host/cpython_board/board.py stands in for the board module). Lines starting "T:" are timings: only their label is compared."""
import argparse, os, re, subprocess, sys, time, statistics
import serial

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
PY = os.path.join(HERE, "..", "board", "py")
TESTS = ["t_arith", "t_str", "t_loop", "t_func", "t_class", "t_gpio", "t_bench"]
LIMITS = ["lim_div", "lim_exc1", "lim_exc2", "lim_exc3", "lim_list", "lim_depth", "lim_fib"]   # run once: what the build cannot do, recorded as seen
log = None
def out(s=""):
    print(s, flush=True)
    if log: log.write(s + "\n"); log.flush()

def cpython_expected(name):
    code = ("import sys; sys.path.insert(0, %r); import runpy; runpy.run_path(%r)" %
            (os.path.join(HERE, "cpython_board"), os.path.join(PY, name + ".py")))
    r = subprocess.run([sys.executable, "-I", "-c", code], capture_output=True, text=True, timeout=60)
    return r.stdout.replace("\r", "").strip().split("\n"), r.returncode

def norm(lines):
    res = []
    for l in lines:
        l = l.strip()
        if l.startswith("T:"): l = l.split()[0]
        res.append(l)
    return res

def read_until(s, pat, limit):
    buf = b""; t0 = time.time()
    while time.time() - t0 < limit:
        buf += s.read(4096)
        i = buf.find(pat)
        if i >= 0:
            j = buf.find(b"\n", i)
            if j >= 0: return buf[:j + 1].decode("latin1"), True
    return buf.decode("latin1"), False

def reset(a):
    subprocess.run(["bash", os.path.join(ROOT, "mspm0l1306", "tools", "ocd.sh"), "reset run"],
                   env=dict(os.environ, PROBE=a.probe), capture_output=True, text=True, timeout=60)

def main():
    global log
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True); ap.add_argument("--probe", required=True)
    ap.add_argument("--runs", type=int, default=3); ap.add_argument("--log")
    ap.add_argument("--no-reset", action="store_true"); ap.add_argument("--tests"); ap.add_argument("--no-limits", action="store_true")
    a = ap.parse_args()
    if a.log:
        import os; os.makedirs(os.path.dirname(os.path.abspath(a.log)), exist_ok=True); log = open(a.log, "w")
    global TESTS
    if a.tests: TESTS = a.tests.split(",")
    exp = {t: cpython_expected(t) for t in TESTS}
    s = serial.Serial(a.port, 921600, timeout=0.05)
    allpass = []; metrics = {}
    for run in range(1, a.runs + 1):
        out("=== run %d ===" % run)
        s.reset_input_buffer()
        if not a.no_reset: reset(a)
        txt, ok = read_until(s, b"@@READY", 5)
        m = re.search(r"@@READY boot_cycles=(\d+)", txt)
        out("ready: " + (txt.strip().splitlines()[-1] if ok else "NOT SEEN: " + repr(txt[-80:])))
        if m: metrics.setdefault("boot_cycles", []).append(int(m.group(1)))
        passed = 0
        for t in TESTS:
            s.reset_input_buffer()
            s.write((t + "\n").encode())
            txt, ok = read_until(s, b"@@END", 60)
            lines = [l for l in txt.replace("\r", "").split("\n")]
            body = [l.rstrip() for l in lines if not l.startswith(("@@", "~"))]     # the "~" lines are the start-up logo, printed once per boot
            while body and not body[-1]: body.pop()
            while body and not body[0]: body.pop(0)
            end = next((l for l in lines if l.startswith("@@END")), "")
            e, rc = exp[t]
            good = ok and norm(body) == norm(e) and " rc=0" in end
            out("%-8s %s  %s" % (t, "PASS" if good else "FAIL", end.strip()))
            if not good:
                out("  got:      " + repr(norm(body)))
                out("  expected: " + repr(norm(e)))
            for l in body:
                if l.startswith("T:"): out("  " + l.strip())
            if good: passed += 1
            mm = re.search(r"ms=(\d+) heapmax=(\d+) leak=(-?\d+) stack=(\d+)", end)
            if mm:
                d = metrics.setdefault(t, {})
                for k, v in zip(("ms", "heapmax", "leak", "stack"), mm.groups()): d.setdefault(k, []).append(int(v))
            for l in body:
                if l.startswith("T:"):
                    k, v = l.split()[0], int(l.split()[1]); metrics.setdefault(k, []).append(v)
        out("run %d: %d of %d programs match CPython" % (run, passed, len(TESTS)))
        if run == 1 and not a.no_limits:
            out("--- limits (programs that do not run to the end in this build; what the board printed) ---")
            for t in LIMITS:
                reset(a)
                txt, ok = read_until(s, b"@@READY", 3)
                s.reset_input_buffer(); s.write((t + "\n").encode())
                txt, ok = read_until(s, b"@@END", 12)
                out("%-9s %s" % (t, "ran to @@END" if ok else "NO @@END"))
                for l in txt.replace("\r", "").split("\n"):
                    if l.strip(): out("    | " + l.strip()[:110])
            reset(a); read_until(s, b"@@READY", 5)
        allpass.append(passed)
    out("")
    out("pass counts per run: %s (of %d)" % (allpass, len(TESTS)))
    if "boot_cycles" in metrics: out("boot_cycles (main to UART ready): %s" % metrics["boot_cycles"])
    for t in TESTS:
        d = metrics.get(t)
        if d: out("%-8s heapmax=%s leak=%s stack=%s ms=%s" % (t, d["heapmax"], d["leak"], d["stack"], d["ms"]))
    for k in sorted(k for k in metrics if k.startswith("T:")): out("%s %s" % (k, metrics[k]))
    return 0 if all(p == len(TESTS) for p in allpass) else 1

if __name__ == "__main__":
    sys.exit(main())
