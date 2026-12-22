#!/usr/bin/env python3
"""Run Zephyr test images on the LP-AM243 R5F0_0 from RAM, N times each, and score the console log.

run.py <logdir> <name> [<name> ...] [--runs 3] [--secs 120]
  name: a build folder under $ZOUT (default /Volumes/Seagate/frl-ports/am243-out-main), made by build.sh.
Needs pyserial and CCStudio (am243x/tools/ram_run.js). The probe serial comes from FRL_PROBE, its console is the probe's
first serial port (/dev/cu.usbmodem<serial>1), opened exclusive. RAM only: nothing is written to flash.
Run it under the probe lock:  python3 tools/frl/lock.py exec --serial PROBE021 -- python3 am243x/zephyr-tests/run.py ...
Verdict per run: PASS (PROJECT EXECUTION SUCCESSFUL), FAIL (PROJECT EXECUTION FAILED or any "FAIL -" line),
HANG (no verdict before --secs), NOLOAD (the load script did not report FRL_RUN).
"""
import argparse, os, re, subprocess, sys, time
import serial

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(HERE, "..", "tools")

def ccs_run():
    r = subprocess.run([sys.executable, os.path.join(HERE, "..", "..", "tools", "frl", "toolpath.py"), "ccs_scripting"], capture_output=True, text=True)
    if r.returncode or not r.stdout.strip():
        sys.exit("CCStudio scripting/run.sh not found")
    return r.stdout.strip()

def run_once(elf, log, port_name, secs, run_sh):
    env = dict(os.environ, AM243X_BARE="1")
    with serial.Serial(port_name, 115200, timeout=0.2, exclusive=True) as port:
        time.sleep(0.5)
        port.reset_input_buffer()
        load = subprocess.run([run_sh, os.path.join(TOOLS, "ram_run.js"), elf], capture_output=True, text=True, timeout=240, env=env)
        if "FRL_RUN" not in load.stdout:
            open(log, "w").write("LOAD FAILED\n" + load.stdout[-1500:] + load.stderr[-1500:])
            return "NOLOAD", 0
        t0, data, sent = time.time(), b"", 0
        while time.time() - t0 < secs:
            data += port.read(4096)
            if data.count(b"send characters") > sent:  # uart_basic_api's read tests each wait for typed characters
                port.write(b"hello\n"); sent += 1
            if b"PROJECT EXECUTION" in data:
                time.sleep(1.0)
                data += port.read(65536)
                break
        dt = time.time() - t0
    text = data.decode("latin-1").replace("\r", "")
    text = re.sub(r"\(ssh://[^)]*\)", "(compiler build string removed)", text)
    open(log, "w").write(text)
    if "PROJECT EXECUTION SUCCESSFUL" in text and not re.search(r"^\s*FAIL - ", text, re.M):
        return "PASS", dt
    if "PROJECT EXECUTION" in text:
        return "FAIL", dt
    return "HANG", dt

a = argparse.ArgumentParser()
a.add_argument("logdir")
a.add_argument("names", nargs="+")
a.add_argument("--runs", type=int, default=3)
a.add_argument("--secs", type=float, default=120)
args = a.parse_args()
probe = os.environ.get("FRL_PROBE") or sys.exit("set FRL_PROBE=<probe serial>")
port_name = os.environ.get("FRL_PORT", "/dev/cu.usbmodem%s1" % probe)
out = os.environ.get("ZOUT", "/Volumes/Seagate/frl-ports/am243-out-main")
run_sh = ccs_run()
os.makedirs(args.logdir, exist_ok=True)
for n in args.names:
    elf = os.path.join(out, n, "zephyr", "zephyr.elf")
    res = []
    for i in range(1, args.runs + 1):
        v, dt = run_once(elf, os.path.join(args.logdir, "%s-run%d.log" % (n, i)), port_name, args.secs, run_sh)
        res.append(v)
        print("%s run%d %s %.1fs" % (n, i, v, dt), flush=True)
    print("SUMMARY %s %s passed %d/%d" % (n, ",".join(res), res.count("PASS"), len(res)), flush=True)
