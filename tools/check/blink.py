#!/usr/bin/env python3
"""Prove an LED is blinking without looking at it: sample the LED pins through the debugger for a few seconds.

  python3 tools/check/blink.py --board mspm0l1306 --probe <your probe serial>
  python3 tools/check/blink.py --board mspm0g3507 --probe <your probe serial> --seconds 5

Reads the chip's GPIO output registers (DOUT) and output-enable registers (DOE) over the XDS110 probe with
OpenOCD, about four times a second, and passes when an LED pin that is enabled as an output changes state.
It reads only; it never writes flash or RAM. Nothing on the board is changed and the program keeps running.

Why: a reader's AI assistant has no eyes. This is the check the agent runs after a blink job, the check a
reader pastes into a report, and the check our own runs use. A camera over the bench is a nice extra, never a requirement.

Boards: the LED pins are TI's own blink example's pins (gpio_toggle_output in the MSPM0 SDK 2.11.00.07)
plus the single LED1 where the board has one. Status per board is in BOARDS; "ran" means this script
passed on that board on this bench, "pins only" means the pins were read from the SDK and the script
has not run on that board yet.

Needs: xPack OpenOCD (set OCD to its folder, or have openocd on PATH), TI's xdsdfu for the probe check
(found under TI's install root: /Applications/ti, ~/ti, /opt/ti or C:/ti; skipped when absent), and the board
on a probe. Run on macOS; Linux and Windows follow TI's documented paths and have not been tried. Exit code 0 on PASS, 1 on FAIL, 2 when it could not read.
"""
import argparse, os, re, shutil, subprocess, sys

GPIO_BASE = {"A": 0x400A0000, "B": 0x400A2000}   # MSPM0 family: GPIOA and GPIOB bases (device headers in the SDK)
DOUT, DOE = 0x1280, 0x12C0                        # DOUT31_0 and DOE31_0 offsets (hw_gpio.h)
BOARDS = {
    # id: (status, [(label, port, bit)]) ; pins from the SDK's gpio_toggle_output ti_msp_dl_config.h for that LaunchPad
    "mspm0l1306": ("ran 2026-10-13", [("PA0 (LED1 red)", "A", 0), ("PA27 (RGB blue)", "A", 27), ("PA26 (RGB red)", "A", 26), ("PA13 (RGB green)", "A", 13)]),
    "mspm0g3507": ("pins only", [("PA0 (LED1 red)", "A", 0), ("PB22 (RGB blue)", "B", 22), ("PB26 (RGB red)", "B", 26), ("PB27 (RGB green)", "B", 27)]),
    "mspm0g3519": ("ran 2026-10-13: FAIL on TI's shipped image (drives none of these pins), PASS on a blink image built for it (PB27 toggled); LED1 is not in the table yet", [("PB22 (RGB)", "B", 22), ("PB26 (RGB)", "B", 26), ("PB27 (RGB)", "B", 27)]),
    "mspm0c1104": ("pins only", [("PA22 (LED)", "A", 22)]),
    "mspm0g5187": ("ran 2026-10-13, PASS on TI's factory image (PA24 toggled)", [("PB13 (LED)", "B", 13), ("PA17 (LED)", "A", 17), ("PA24 (LED)", "A", 24)]),
}


def openocd_bin():
    ocd = os.environ.get("OCD") or os.path.expanduser("~/zephyr-toolchain/xpack-openocd-0.12.0-7")
    b = os.path.join(ocd, "bin", "openocd")
    if os.path.exists(b):
        return b, os.path.join(ocd, "openocd", "scripts")
    w = shutil.which("openocd")
    if w:
        return w, None
    sys.exit("openocd not found: set OCD to the xPack OpenOCD folder or put openocd on PATH (exit 2)")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--board", required=True, choices=sorted(BOARDS))
    ap.add_argument("--probe", required=True, help="XDS110 serial number (xdsdfu -e lists them)")
    ap.add_argument("--seconds", type=float, default=3.0)
    ap.add_argument("--interval", type=float, default=0.25, help="seconds between samples")
    a = ap.parse_args()
    status, leds = BOARDS[a.board]
    import glob
    roots = [os.environ.get("TI_ROOT_OVERRIDE", ""), "/Applications/ti", os.path.expanduser("~/ti"), "/opt/ti", "C:/ti", "/c/ti", "/mnt/c/ti"]   # TI's defaults per OS
    found = [x for r in roots if r for x in glob.glob(os.path.join(r, "ccs*", "ccs", "ccs_base", "common", "uscif", "xds110", "xdsdfu*"))]
    xdsdfu = os.environ.get("XDSDFU") or (found[0] if found else "")
    if xdsdfu and os.path.exists(xdsdfu):
        seen = subprocess.run([xdsdfu, "-e"], capture_output=True, text=True).stdout
        if not re.search(rf"Serial Num:\s*{re.escape(a.probe)}\b", seen):
            print(f"probe {a.probe} not found by xdsdfu"); sys.exit(2)
    ports = sorted({p for _, p, _ in leds})
    cmds = [f"mdw 0x{GPIO_BASE[p] + DOE:08x}" for p in ports]
    n = max(2, int(a.seconds / a.interval))
    for _ in range(n):
        cmds += [f"mdw 0x{GPIO_BASE[p] + DOUT:08x}" for p in ports] + [f"sleep {int(a.interval * 1000)}"]
    ocd, scripts = openocd_bin()
    args = [ocd] + (["-s", scripts] if scripts else []) + ["-c", "gdb_port disabled", "-c", "tcl_port disabled", "-c", "telnet_port disabled",
            "-f", "interface/xds110.cfg", "-c", f"adapter serial {a.probe}", "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg", "-c", "init"]
    for c in cmds:
        args += ["-c", c]
    args += ["-c", "shutdown"]
    try:
        out = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=60 + a.seconds).stdout   # OpenOCD prints register reads on stderr
    except subprocess.TimeoutExpired:
        print("OpenOCD did not answer"); sys.exit(2)
    def words(addr):
        return [int(m, 16) for m in re.findall(rf"0x{addr:08x}: ([0-9a-f]{{8}})", out)]
    doe = {p: words(GPIO_BASE[p] + DOE) for p in ports}
    dout = {p: words(GPIO_BASE[p] + DOUT) for p in ports}
    if any(not doe[p] or len(dout[p]) < 2 for p in ports):
        print("no GPIO read; OpenOCD said:\n" + out[-800:]); sys.exit(2)
    print(f"{a.board} on probe {a.probe}: {len(dout[ports[0]])} samples over {a.seconds:g} s (script status for this board: {status})")
    passed = False
    for label, p, bit in leds:
        vals = [(v >> bit) & 1 for v in dout[p]]
        changes = sum(x != y for x, y in zip(vals, vals[1:]))
        en = (doe[p][0] >> bit) & 1
        print(f"  {label}: output enabled {en}, samples {''.join(map(str, vals))}, changes {changes}")
        passed |= bool(en and changes)
    print("RESULT:", "PASS, an LED pin toggled" if passed else f"FAIL, no LED pin toggled in {a.seconds:g} s")
    sys.exit(0 if passed else 1)


if __name__ == "__main__":
    main()
