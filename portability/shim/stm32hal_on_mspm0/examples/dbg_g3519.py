#!/usr/bin/env python3
"""Runs one of ST's console-less examples on the LP-MSPM0G3519 and reads its state through the debugger (OpenOCD), because the example prints nothing.
  dbg_g3519.py <name> <run N>     PROBE, CONSOLE (for run.sh) and OUT (the build folder) come from the environment; writes logs/mspm0g3519/<name>-run<N>.log
 - st_gpio_iotoggle: 40 reads of GPIOA's output register 25 ms apart; counts changes of bit 0 (PA0, ST's LED4 by the build flags)
 - st_iwdg_reset: records where the program waits (informational)
 - st_tim_pwmoutput, st_dac_simple: no Error_Handler pattern on the console in 12 s after a debugger reset and a program counter in ST's main loop"""
import os, re, subprocess, sys
def tool(*a):  # a helper's output, or stop: nothing below is read against a partial result
    r = subprocess.run(list(a), capture_output=True, text=True)
    if r.returncode or not r.stdout.strip(): sys.exit(f"dbg_g3519: {' '.join(a[:3])} failed (status {r.returncode}): {r.stderr.strip()[:200]}")
    return r.stdout.strip()
name, n = sys.argv[1], sys.argv[2]
here = os.path.dirname(os.path.abspath(__file__)); layer = os.path.dirname(here); repo = os.path.abspath(os.path.join(layer, "../../.."))
out = os.environ.get("OUT", os.path.join(layer, "out")); probe = os.environ["PROBE"]
log = os.path.join(layer, "logs", "mspm0g3519", f"{name}-run{n}.log")
env = dict(os.environ, BOARD="mspm0g3519", NOVERIFY="1")
r = subprocess.run(["bash", os.path.join(layer, "run.sh"), os.path.join(out, name, name + ".out"), log + ".console", "3"], env=env, capture_output=True, text=True)
if r.returncode: sys.exit(f"dbg_g3519: flashing {name} failed (status {r.returncode}); see {log}.console.flash. {r.stderr.strip()[-300:]}")   # a stale or missing image stops here
ocd = tool(sys.executable, os.path.join(repo, "tools/frl/toolpath.py"), "openocd")
root = os.path.dirname(os.path.dirname(ocd))
def read(cmds):
    a = [ocd, "-s", os.path.join(root, "openocd/scripts"), "-c", "gdb_port disabled", "-c", "tcl_port disabled", "-c", "telnet_port disabled", "-f", "interface/xds110.cfg",
         "-c", f"adapter serial {probe}", "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg", "-c", "init"]
    for c in cmds: a += ["-c", c]
    r = subprocess.run(a + ["-c", "shutdown"], capture_output=True, text=True)
    if r.returncode: sys.exit(f"dbg_g3519: OpenOCD failed (status {r.returncode}): {(r.stdout + r.stderr).strip()[-300:]}")
    return r.stdout + r.stderr
lines = []
if name == "st_gpio_iotoggle":
    cmds = []
    for _ in range(40): cmds += ["mdw 0x400A1280 1", "sleep 25"]
    txt = read(cmds); v = [int(m, 16) & 1 for m in re.findall(r"0x400a1280: ([0-9a-f]{8})", txt)]
    ch = sum(a != b for a, b in zip(v, v[1:]))
    lines.append(f"PA0 output bit over {len(v)} reads 25 ms apart: {''.join(map(str, v))}"); lines.append(f"RESULT {'PASS' if len(v) >= 30 and ch >= 6 else 'FAIL'} {ch} changes")
elif name in ("st_tim_pwmoutput", "st_dac_simple", "st_iwdg_reset"):
    # the debugger reads peripheral registers other than GPIO's as 0 on this board, so the check is: ST's Error_Handler (LED4 on or blinking, which the layer's
    # BSP trace prints) never ran in 12 s, and the program counter sits in ST's own end loop or main loop, not in the default handler
    # every OpenOCD connect resets this board (mspm0g3519/FAQ.md), so the reset, the wait and the read of the program counter are one OpenOCD session
    cap = subprocess.Popen([sys.executable, os.path.join(layer, "capture.py"), os.environ["CONSOLE"], "115200", log + ".console", "N"])
    regs = ["mdw 0x4086B800 1", "mdw 0x4086B808 1", "mdw 0x4086B810 2"] if name == "st_tim_pwmoutput" else ["mdw 0x40019100 1", "mdw 0x40019200 1"] if name == "st_dac_simple" else []
    txt = read(["reset run", "sleep 12000", "halt", "reg pc"] + regs + ["resume", "sleep 7", "halt", "mdw 0x4086B800 1"] * (name == "st_tim_pwmoutput"))
    cap.terminate(); cap.wait()
    cons = open(log + ".console", errors="replace").read()
    errs = cons.count("BSP_LED_On") + cons.count("BSP_LED_Toggle")
    m = re.search(r"pc \(/32\): 0x([0-9a-f]+)", txt); pc = int(m.group(1), 16) if m else None
    fn = "unknown"
    if pc is not None:
        nm = tool(os.path.join(os.path.dirname(tool(sys.executable, os.path.join(repo, "tools/frl/toolpath.py"), "ticlang")), "tiarmnm"), "-n", os.path.join(out, name, name + ".out"))
        syms = sorted((int(l.split()[0], 16), l.split()[2]) for l in nm.split("\n") if len(l.split()) == 3 and l.split()[1] in "tTwW")
        fn = [n for a, n in syms if a <= pc][-1]
    lines.append(f"console in 12 s after a debugger reset: {errs} BSP_LED_On or Toggle lines (the Error_Handler pattern); program counter {hex(pc) if pc is not None else 'unknown'} in {fn}")
    w = [int(x, 16) for l in txt.split("\n") for m in [re.match(r"0x40[0-9a-f]{6}: ((?:[0-9a-f]{8} ?)+)", l)] if m for x in m.group(1).split()]
    ok = errs == 0 and fn in ("main", "HAL_Delay", "HAL_PWR_EnterSTOPMode")
    if name == "st_tim_pwmoutput" and len(w) >= 5:
        load, cc0, cc1 = w[1], w[2], w[3]; lines.append(f"TIMG7 load {load}, compare 0 {cc0} ({cc0 / load:.3f} of the load), compare 1 {cc1} ({cc1 / load:.3f}), counter {w[0]} then {w[4] if len(w) > 4 else 'n/a'}")
        ok = ok and abs(load - 2295) <= 1 and abs(cc0 - load * 0.5) < 25 and abs(cc1 - load * 0.625) < 25 and (len(w) < 5 or w[0] != w[4])
    elif name == "st_dac_simple" and len(w) >= 2:
        lines.append(f"DAC0 CTL0 0x{w[0]:08x} DATA0 0x{w[1]:08x}"); ok = ok and (w[1] & 0xFFF) == 0xFF0
    elif name == "st_iwdg_reset":
        lines.append(f"RESULT {'NOT RUN' if errs == 0 and fn == 'main' else 'FAIL'}: the example waits in main (its LSI-frequency step waits for two input-capture interrupts of the LSI on TIM16, which this chip has no source for); no LED line in 12 s")
        ok = None
    else: ok = False
    if ok is not None: lines.append(f"RESULT {'PASS' if ok else 'FAIL'}")
open(log, "w").write("# debugger read after the example ran\n" + "\n".join(lines) + "\n")
print("\n".join(lines))
