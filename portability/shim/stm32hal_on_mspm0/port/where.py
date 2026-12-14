#!/usr/bin/env python3
"""where.py <probe> <image.out> [seconds]: reset the board, wait, halt, print pc/lr/xPSR and the function each address is in (one OpenOCD session)."""
import os, re, subprocess, sys
repo = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", ".."))
probe, img, secs = sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 3
ocd = subprocess.run([sys.executable, repo + "/tools/frl/toolpath.py", "openocd"], capture_output=True, text=True).stdout.strip()
root = os.path.dirname(os.path.dirname(ocd))
cfg = open(repo + "/portability/shim/stm32hal_on_mspm0/examples/dbg_g3519.py").read()
iface = re.search(r'"-f", "(interface/[^"]+)"', cfg).group(1)
a = [ocd, "-s", os.path.join(root, "openocd/scripts"), "-c", "gdb_port disabled", "-c", "tcl_port disabled", "-c", "telnet_port disabled", "-f", iface,
     "-c", f"adapter serial {probe}", "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg", "-c", "init",
     "-c", "reset run", "-c", f"sleep {secs * 1000}", "-c", "halt", "-c", "reg pc", "-c", "reg lr", "-c", "reg xPSR", "-c", "reg sp", "-c", "resume", "-c", "shutdown"]
r = subprocess.run(a, capture_output=True, text=True)
txt = r.stdout + r.stderr
print("\n".join(l for l in txt.splitlines() if re.search(r"^(pc|lr|xPSR|sp|msp|psp)\b|halted|Error|xPSR:", l))[:1500])
cc = subprocess.run(["bash", "-c", f". {repo}/tools/frl/toolpaths.sh && echo $CC"], capture_output=True, text=True).stdout.strip()
for name in ("pc", "lr"):
    m = re.search(rf"^{name} \(/32\): (0x[0-9a-fA-F]+)", txt, re.M)
    if m:
        ad = int(m.group(1), 16) & ~1
        s = subprocess.run([cc + "/bin/tiarmaddr2line", "-f", "-e", img, hex(ad)], capture_output=True, text=True).stdout.strip().replace("\n", "  ")
        print(name, hex(ad), s[-160:])
