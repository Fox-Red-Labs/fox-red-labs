#!/usr/bin/env python3
"""Run a Unity suite on the LP-MSPM0C1104 and check what Unity reported.

  run_suite.py --port /dev/cu.usbmodem<serial>1 --mac <mac binary> --log-dir logs --tag assert [--runs 3] [--prefix-check]
  run_suite.py --port ... --tag hw --expect-all-pass                         (no Mac build: the suite tests the chip)

The board waits for the byte 'g', runs the whole suite, prints Unity's output followed by lines that start "#FRL"
(cycle counts, stack use), then resets itself. For every run this script:
  * drops the "#FRL" lines and compares the rest, line for line, with the Mac binary's output;
  * with --prefix-check, checks each test's result against its name: test_PASS_* must PASS, test_FAIL_* must FAIL,
    test_IGN_* must IGNORE (the failing tests fail on purpose);
  * checks the summary counts, which must equal the Mac's.
Checks are counted one by one. "Host checks" is how many of those held: it measures whether Unity reported what it
should, and is not Unity's own failure count (the suites contain tests that are meant to fail).
Run it with a Python that has pyserial.
"""
import argparse, os, re, subprocess, sys, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True)
ap.add_argument("--baud", type=int, default=921600)
ap.add_argument("--mac")
ap.add_argument("--log-dir", required=True)
ap.add_argument("--tag", required=True)
ap.add_argument("--runs", type=int, default=3)
ap.add_argument("--prefix-check", action="store_true")
ap.add_argument("--expect-all-pass", action="store_true", help="every test must PASS (suites that test the hardware)")
ap.add_argument("--timeout", type=float, default=20.0)
a = ap.parse_args()
os.makedirs(a.log_dir, exist_ok=True)

RESULT = re.compile(r"^([^:]+):(\d+):(\w+):(PASS|FAIL|IGNORE|INFO)\b")
SUMMARY = re.compile(r"^(\d+) Tests (\d+) Failures (\d+) Ignored")

def mac_lines():
    out = subprocess.run([a.mac], capture_output=True, text=True, cwd=os.path.dirname(os.path.abspath(a.mac))).stdout
    return out.replace("\r", "").split("\n")

def run_board(ser):
    """one run: wait for READY, send g, read until '#FRL END'; returns (unity lines, #FRL dict, seconds)"""
    ser.reset_input_buffer()
    t0 = time.time(); buf = b""
    while time.time() - t0 < 4.0 and b"#FRL READY" not in buf:
        buf += ser.read(ser.in_waiting or 1)
    ser.write(b"g")
    t1 = time.time(); buf = b""
    while time.time() - t1 < a.timeout and b"#FRL END" not in buf:
        buf += ser.read(ser.in_waiting or 1)
    dt = time.time() - t1
    text = buf.decode("latin-1").replace("\r", "")
    lines = text.split("\n")
    frl = {}
    keep = []
    for l in lines:
        if l.startswith("#FRL "):
            if "=" in l:
                k, v = l[5:].split("=", 1); frl[k] = int(v)
        else: keep.append(l)
    return keep, frl, dt, text

def tests_of(lines):
    """name -> list of (result, line) in order"""
    d = {}
    for l in lines:
        m = RESULT.match(l)
        if m: d.setdefault(m.group(3), []).append((m.group(4), l))
    return d

mac = None
if a.mac:
    mac = mac_lines()
    open(os.path.join(a.log_dir, f"{a.tag}-mac.txt"), "w").write("\n".join(mac))
tot_ok = tot_n = 0
ser = serial.Serial(a.port, a.baud, timeout=0.05)
all_runs = []
for run in range(1, a.runs + 1):
    lines, frl, dt, raw = run_board(ser)
    open(os.path.join(a.log_dir, f"{a.tag}-run{run}-board.txt"), "w").write(raw)
    checks = []        # (what, ok, detail)
    bt = tests_of(lines)
    summ = next((SUMMARY.match(l) for l in lines if SUMMARY.match(l)), None)
    checks.append(("the run ended with Unity's summary line", summ is not None, ""))
    checks.append(("the board finished and reset itself (#FRL END)", "stack_peak" in frl, ""))
    if mac is not None:
        mt = tests_of(mac)
        for name in mt:
            ok = bt.get(name) == mt[name]
            detail = "" if ok else f"board {bt.get(name)} mac {mt[name]}"
            checks.append((f"{name}: lines equal the Mac's", ok, detail))
        checks.append(("same set of tests ran", set(bt) == set(mt), f"only board: {sorted(set(bt)-set(mt))} only mac: {sorted(set(mt)-set(bt))}"))
        extra_b = [l for l in lines if l.strip() and not RESULT.match(l)]
        extra_m = [l for l in mac if l.strip() and not RESULT.match(l)]
        checks.append(("summary, breaker and verdict lines equal the Mac's", extra_b == extra_m, f"{extra_b} vs {extra_m}"))
        ms = next((SUMMARY.match(l) for l in mac if SUMMARY.match(l)), None)
        checks.append(("counts (Tests, Failures, Ignored) equal the Mac's", bool(summ and ms and summ.groups() == ms.groups()),
                       f"board {summ.groups() if summ else None} mac {ms.groups() if ms else None}"))
        checks.append(("whole output equal, line for line", [l for l in lines if l.strip()] == [l for l in mac if l.strip()], ""))
    if a.prefix_check:
        want = {"PASS": "PASS", "FAIL": "FAIL", "IGN": "IGNORE"}
        for name, res in bt.items():
            kind = name.split("_")[1] if name.startswith("test_") else ""
            final = [r for r, _ in res if r != "INFO"]
            checks.append((f"{name}: reported {want.get(kind)} as its name says", final == [want.get(kind)], f"got {final}"))
    if a.expect_all_pass:
        for name, res in bt.items():
            final = [r for r, _ in res if r != "INFO"]
            checks.append((f"{name}: PASS", final == ["PASS"], f"got {[l for _, l in res]}"))
        checks.append(("Unity reports 0 Failures and 0 Ignored", bool(summ and summ.group(2) == "0" and summ.group(3) == "0"), ""))
    ok = sum(1 for _, o, _ in checks if o)
    bad = [c for c in checks if not c[1]]
    print(f"run {run}: host checks {ok} of {len(checks)} passed; Unity says {summ.group(0).strip() if summ else 'nothing'}; "
          f"board time {dt:.2f} s; {', '.join(f'{k}={v}' for k, v in frl.items())}")
    for w, _, d in bad: print("   FAILED CHECK:", w, d)
    tot_ok += ok; tot_n += len(checks)
    all_runs.append((ok, len(checks), frl))
print(f"TOTAL host checks {tot_ok} of {tot_n} over {a.runs} runs: {'PASS' if tot_ok == tot_n else 'FAIL'}")
sys.exit(0 if tot_ok == tot_n else 1)
