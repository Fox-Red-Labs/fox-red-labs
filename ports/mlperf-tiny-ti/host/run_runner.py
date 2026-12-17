#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Run the unmodified MLPerf Tiny host runner (third-party/mlperf-tiny/runner) against ONE device.

The runner's own device scan opens every USB serial port it finds and sends `name%` to each. On a bench with many
boards that talks to the wrong ones, so this wrapper replaces only that scan. Everything else (the test scripts, the
data set reader, timing, accuracy and throughput summaries) is the runner's own code.

  run_runner.py --port /dev/cu.usbmodemXXXX --baud 115200 --mode a --data <datasets folder> [--tests <yaml>]
  run_runner.py --vdut <out>/vdut-kws --mode p --data <datasets folder>      no board: the Mac build on a pseudo-terminal

--mode a (accuracy: every file once) or p (performance: 5 windows). --tests defaults to the runner's own
tests_accuracy.yaml or tests_performance.yaml. --infer N raises the inferences per window in performance mode, so a
window lasts the 10 s the rules ask for (the yaml default suits a slow reference board).
--limit K sends only the first K files in accuracy mode (a quick check, not a result).
The result folder (log.txt, results.txt, results.json) is made under --out (default: the current folder).
Needs: pyserial, pyyaml, numpy, scikit-learn, matplotlib (the runner imports them).
"""
import argparse, json, os, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
RUNNER = os.path.join(HERE, "..", "..", "..", "third-party", "mlperf-tiny", "runner")

ap = argparse.ArgumentParser()
ap.add_argument("--port"); ap.add_argument("--vdut"); ap.add_argument("--baud", type=int, default=115200)
ap.add_argument("--mode", choices=["a", "p"], required=True); ap.add_argument("--data", required=True)
ap.add_argument("--tests"); ap.add_argument("--infer", type=int); ap.add_argument("--limit", type=int)
ap.add_argument("--out", default="."); ap.add_argument("--name", default="dut")
a = ap.parse_args()
if bool(a.port) == bool(a.vdut): sys.exit("give exactly one of --port and --vdut")
a.data = os.path.abspath(a.data)
if a.vdut: a.vdut = os.path.abspath(a.vdut)
tests = os.path.abspath(a.tests) if a.tests else os.path.join(RUNNER, "tests_accuracy.yaml" if a.mode == "a" else "tests_performance.yaml")
os.makedirs(a.out, exist_ok=True); os.chdir(a.out)   # the runner writes sessions/<time>/ in the current folder

proc = None
if a.vdut:
    # A pseudo-terminal pair: the program gets one end as stdin and stdout, the runner opens the other by name.
    master, slave = os.openpty()
    proc = subprocess.Popen([a.vdut], stdin=master, stdout=master, close_fds=True)
    a.port = os.ttyname(slave)          # keep `slave` open here so the pair lives across the runner's open and close

sys.path.insert(0, RUNNER)
import yaml
import main, script                      # the runner, unmodified
from device_under_test import DUT

class OnePort(dict):
    """Stands in for the runner's DeviceManager: one DUT on the named port, no interface board, no power monitor."""
    def __init__(self, cfg, desired_baud, mode):
        super().__init__(); self.baud = desired_baud
    def scan(self):
        self["dut"] = {"type": "dut", "instance": DUT(a.port, self.baud)}
main.DeviceManager = OnePort

script_def = yaml.safe_load(open(tests))
if a.infer or a.limit:
    for model, t in script_def.items():
        for step in t.get("script", []):
            if not isinstance(step, dict): continue
            key = list(step)[0]; body = step[key]
            if a.mode == "p" and a.infer:
                step[key] = [("infer %d %s" % (a.infer, s.split()[2]) if isinstance(s, str) and s.startswith("infer") else s) for s in body]
            if a.mode == "a" and a.limit and key.strip() == "loop":
                step["loop %d" % a.limit] = step.pop(key)

dut_cfg = {"name": a.name, "type": "dut", "baud": a.baud}
t0 = time.time()
try:
    res, power = main.run_test([dut_cfg], dut_cfg, script_def, a.data, a.mode)
    session = os.path.dirname(script.log_filename)
    for r in res: r["mode"] = a.mode
    main.summarize_result(res, power, mode=a.mode, results_file=os.path.join(session, "results.txt"))
    json.dump(res, open(os.path.join(session, "results.json"), "w"), default=str)
    errors = [r["error"] for r in res if isinstance(r, dict) and "error" in r]
    print("RUNNER", json.dumps({"session": os.path.abspath(session), "mode": a.mode, "model": dut_cfg.get("model"),
                                "entries": len(res), "errors": errors, "seconds": round(time.time() - t0, 1)}))
finally:
    if proc: proc.terminate()
