#!/usr/bin/env python3
"""Flash-free proof that a pin toggles: reads GPIOA's data-out register 40 times, 25 ms apart, through the debug port without stopping or resetting the chip, and writes the samples.
  pin_sample.py <openocd folder> <probe serial> <pin number> <log>      prints PASS when both levels are seen and the level changed at least 4 times"""
import subprocess, sys, re
ocd, probe, pin, log = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
cmds = ["gdb port disabled", "tcl port disabled", "telnet port disabled"]
args = [ocd + "/bin/openocd", "-s", ocd + "/openocd/scripts"]
for c in cmds: args += ["-c", c]
args += ["-f", "interface/xds110.cfg", "-c", f"adapter serial {probe}", "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg",
         "-c", "mspm0x.cpu configure -event examine-start {}", "-c", "init"]
for i in range(40): args += ["-c", "echo \"S [mdw 0x400A1280 1]\"", "-c", "sleep 25"]
args += ["-c", "shutdown"]
r = subprocess.run(args, capture_output=True, text=True); out = r.stdout + r.stderr
vals = [(int(m.group(1), 16) >> pin) & 1 for m in re.finditer(r"S 0x[0-9a-f]+: ([0-9a-f]{8})", out)]
ch = sum(1 for a, b in zip(vals, vals[1:]) if a != b)
res = f"{'PASS' if len(vals) >= 30 and len(set(vals)) == 2 and ch >= 4 else 'FAIL'} {len(vals)} samples of bit {pin}, {ch} changes, levels seen {sorted(set(vals))}"
open(log, "w").write("samples " + "".join(map(str, vals)) + "\n" + res + "\n")
print(res)
