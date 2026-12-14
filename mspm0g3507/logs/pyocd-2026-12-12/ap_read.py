#!/usr/bin/env python3
"""Read IDR (0xFC), BASE (0xF8) and CFG (0xF4) of access ports 0 to 4 with OpenOCD, under the probe lock. Read only.
  python3 ap_read.py <repo> <probe serial> <log file>"""
import os, subprocess, sys
repo, serial, log = sys.argv[1:4]
ocd = os.path.expanduser("~/xpack-openocd-0.12.0-7/bin/openocd")
cmd = [sys.executable, repo + "/tools/frl/lock.py", "exec", "--serial", serial, "--", ocd, "-f", "interface/xds110.cfg",
       "-c", "adapter serial " + serial, "-f", "target/ti_mspm0.cfg", "-c", "init", "-c", "dap names"]
for ap in range(5):
    for r in ("0xfc", "0xf8", "0xf4"):
        cmd += ["-c", 'echo "AP%d reg %s = [mspm0x.dap apreg %d %s]"' % (ap, r, ap, r)]
cmd += ["-c", "shutdown"]
p = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
open(log, "w").write(p.stdout + p.stderr)
print("exit", p.returncode, "; ".join(l for l in (p.stdout + p.stderr).splitlines() if l.startswith("AP")))
