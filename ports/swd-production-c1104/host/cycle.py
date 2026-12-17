#!/usr/bin/env python3
"""Production-style programming cycles for an MSPM0C1104 over SWD only (probe on the Mac, chip on the other end).

  PROBE=<probe serial> python3 host/cycle.py <image.out|image.bin> [--cycles 3] [--log-dir logs]

Each cycle: halt, program with verify, read the flash back and compare with the image, start the program,
then sample the LED pin (tools/check/blink.py). Every step is timed. Raw OpenOCD output goes to the log
folder; a few summary lines go to stdout. Never erases NONMAIN, never mass-erases, never resets the chip's
boot configuration.
"""
import argparse, os, subprocess, sys, time, pathlib, hashlib
REPO = pathlib.Path(__file__).resolve().parents[3]
ap = argparse.ArgumentParser(); ap.add_argument("image"); ap.add_argument("--cycles", type=int, default=3)
ap.add_argument("--log-dir", default="logs"); ap.add_argument("--no-blink", action="store_true")
a = ap.parse_args()
probe = os.environ["PROBE"]
ocd = pathlib.Path(subprocess.check_output([sys.executable, REPO/"tools/frl/toolpath.py", "openocd"], text=True).strip())
root = ocd.parent.parent
scripts = root/"openocd"/"scripts"
def run(cmds, log):
    args = [str(root/"bin"/"openocd"), "-s", str(scripts)]
    for c in ["gdb port disabled", "tcl port disabled", "telnet port disabled"]: args += ["-c", c]
    args += ["-f", "interface/xds110.cfg", "-c", f"adapter serial {probe}", "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg", "-c", "init"]
    for c in cmds: args += ["-c", c]
    args += ["-c", "shutdown"]
    t = time.time(); p = subprocess.run(args, capture_output=True, text=True); dt = time.time() - t
    out = (p.stdout + p.stderr).replace(probe, "<probe serial>")
    pathlib.Path(log).write_text(out)
    return p.returncode, dt, out
img = pathlib.Path(a.image).resolve()
size = img.stat().st_size
logd = pathlib.Path(a.log_dir); logd.mkdir(exist_ok=True)
ok_all = True
for n in range(1, a.cycles + 1):
    rb = logd.parent/"out"/f"readback-{n}.bin"; rb.parent.mkdir(exist_ok=True)
    rc1, t1, o1 = run(["reset halt", f"program {img} verify", "reset run"], logd/f"cycle{n}-program.log")
    verified = "Verified OK" in o1 and rc1 == 0
    rc2, t2, o2 = run(["reset halt", f"dump_image {rb} 0x0 0x4000", "reset run"], logd/f"cycle{n}-readback.log")
    cmpok = None
    if img.suffix == ".bin" and rb.exists():
        cmpok = rb.read_bytes()[:size] == img.read_bytes()
    blink = "skipped"
    if not a.no_blink:
        b = subprocess.run([sys.executable, str(REPO/"tools/check/blink.py"), "--board", "mspm0c1104", "--probe", probe, "--seconds", "4"], capture_output=True, text=True)
        (logd/f"cycle{n}-blink.log").write_text((b.stdout + b.stderr).replace(probe, "<probe serial>"))
        blink = "PASS" if b.returncode == 0 else "FAIL"
    h = hashlib.sha256(rb.read_bytes()).hexdigest()[:16] if rb.exists() else "none"
    print(f"cycle {n}: program+verify {t1:.2f} s ({'ok' if verified else 'FAIL'}), readback {t2:.2f} s, cmp={cmpok}, blink={blink}, flash sha256 {h}")
    ok_all &= verified
sys.exit(0 if ok_all else 1)
