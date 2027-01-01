#!/usr/bin/env python3
"""probe-rs 3313 matrix. Run under tools/frl/lock.py exec. Env: PROBE, RUN (folder with rel/ master/ images/)."""
import os, subprocess, sys, time, datetime
P = os.environ["PROBE"]; RUN = os.environ["RUN"]
HERE = os.path.dirname(os.path.abspath(__file__)); REPO = HERE.split("/docs/research/")[0]
TOOL = {"0.32.0": RUN + "/rel/probe-rs-tools-aarch64-apple-darwin/probe-rs", "master": RUN + "/master/bin/probe-rs"}
SLEEP = RUN + "/images/timx_timer_mode_periodic_standby/timx_timer_mode_periodic_standby.out"
BLINK = RUN + "/images/gpio_toggle_output/gpio_toggle_output.out"
TICK = REPO + "/mspm0l1306/bench/power/energy/build-TICK-SLEEPCFG/energy.out"
RESET = "/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xds110reset"
LOG = open(HERE + "/logs/" + sys.argv[1] + ".log", "a")

def say(s):
    for a, b in ((P, "<probe serial>"), (RUN, "<run>"), (REPO, "<repo>"), (os.path.expanduser("~"), "~")):
        s = s.replace(a, b)
    print(s, flush=True); LOG.write(s + "\n"); LOG.flush()

def sh(cmd, env=None, quiet=False, timeout=90):
    say("$ " + " ".join(cmd)); t = time.time()
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, env=dict(os.environ, **(env or {})))
        rc, out = r.returncode, r.stdout + r.stderr
    except subprocess.TimeoutExpired:
        rc, out = "timeout", ""
    if not quiet or rc != 0: say(out.rstrip())
    say(f"[exit {rc}, {time.time()-t:.2f} s]")
    return rc, out

def pr(tool, op, *args, extra=(), env=None, quiet=False):
    base = [TOOL[tool], op, "--chip", "MSPM0L1306", "--protocol", "swd", "--probe", "0451:bef3-5:" + P]
    return sh(base + list(extra) + list(args), env=env, quiet=quiet)

def ocd(*cmds):
    rc, out = sh([REPO + "/mspm0l1306/tools/ocd.sh", *cmds], env={"PROBE": P}, quiet=True)
    if rc != 0: say("SETUP FAILED, stopping"); sys.exit(1)

def flash(img): ocd("reset halt", f"program {img} verify", "reset run")
def blank():    ocd("reset halt", "flash erase_address 0x0 0x10000", "flash erase_check 0")
def settle(wait=15):
    sh([RESET, "-a", "toggle", "-d", "100", "-s", P], quiet=True); say(f"(wait {wait} s)"); time.sleep(wait)
def dout(tool):
    vals = []
    for _ in range(8):
        rc, out = pr(tool, "read", "b32", "0x400A1280", "1", quiet=True)
        vals.append(out.strip().splitlines()[-1] if rc == 0 else "FAIL"); time.sleep(0.13)
    say("GPIOA DOUT 8 reads: " + " ".join(vals))
say("== " + datetime.datetime.now().isoformat(timespec="seconds") + " " + " ".join(sys.argv[1:]))
exec(open(HERE + "/" + sys.argv[2]).read())
