#!/usr/bin/env python3
"""Read TIMG0 (the PWM0 generator 0 stand-in) over the debugger while pwm_reload_interrupt runs: LOAD, CC0 and the counter, five samples.
Run under the probe lock after the image is flashed. Read-only.   pwm_check.py <log>"""
import json, pathlib, re, sys, time
ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools" / "frl")); import target
board = json.load(open(ROOT / "data" / "routes.json"))["boards"]["mspm0g3507"]
rows = ["# pwm_reload_interrupt: TIMG0 LOAD (0x40085808), CC0 (0x40085810), CTR (0x40085800), five reads 150 ms apart, 2.5 s after the debugger attach reset the chip"]
# OpenOCD's attach resets the chip, so the program starts over: wait for its set-up (about 1.5 s with the UART text), then read five times in one session
cmds = ["sleep 2500"]
for i in range(5):
    cmds += ["mdw 0x40085808 1", "mdw 0x40085810 1", "mdw 0x40085800 1", "sleep 150"]
c, o = target.run(board, "MG350001", cmds, timeout=90, halt_ok=False)
L = [l.strip() for l in o.splitlines() if re.match(r"0x[0-9a-f]+:", l.strip())]
for i in range(0, len(L), 3): rows.append(" | ".join(L[i:i + 3]))
pathlib.Path(sys.argv[1]).write_text("\n".join(rows) + "\n"); print("\n".join(rows))
