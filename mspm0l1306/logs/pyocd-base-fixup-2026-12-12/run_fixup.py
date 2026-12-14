#!/usr/bin/env python3
"""Run `pyocd cmd ... -c "read32 0x0 0x100"` under the probe lock with a 40 s limit, keep the output, and compare the
64 words with a backup's main flash. Read only.
  python3 run_fixup.py <repo> <pyocd> <pack> <target> <probe> <backup main-flash.bin> <log> [--script FILE] [--limit]
--limit adds `-O cmsis_dap.limit_packets=true`."""
import os, re, signal, struct, subprocess, sys
repo, pyocd, pack, target, probe, backup, log = sys.argv[1:8]
script = sys.argv[sys.argv.index("--script") + 1] if "--script" in sys.argv else None
cmd = [sys.executable, repo + "/tools/frl/lock.py", "exec", "--serial", probe, "--", pyocd, "cmd", "--pack", pack, "-t", target, "-u", probe]
if "--limit" in sys.argv: cmd += ["-O", "cmsis_dap.limit_packets=true"]
if script: cmd += ["--script", script]
cmd += ["-c", "read32 0x0 0x100"]
p = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, start_new_session=True)
note = ""
try:
    out, _ = p.communicate(timeout=40)
except subprocess.TimeoutExpired:
    os.killpg(p.pid, signal.SIGTERM); out, _ = p.communicate(); note = "no exit in 40 s, stopped"
shown = " ".join(("pyocd" if a == pyocd else "<pack>" if a == pack else "pyocd_user.py" if a == script else a) for a in cmd[6:])
words = []
for l in out.splitlines():
    m = re.match(r"^([0-9a-f]{8}):\s+((?:[0-9a-f]{8}\s+)+)\|", l)
    if m: words += [int(w, 16) for w in m.group(2).split()]
want = list(struct.unpack("<64I", open(backup, "rb").read()[:256]))
verdict = "64 words EQUAL to the backup" if words == want else "words read: %d, not equal to the backup" % len(words)
res = note or "exit=%d" % p.returncode
open(log, "w").write("$ " + shown + "\n" + out + res + "\ncheck: " + verdict + "\n")
fix = [l for l in out.splitlines() if "base fixup" in l]
err = [l for l in out.splitlines() if " E " in l]
print("%s; %s; %s%s" % (res, verdict, fix[0][-75:] if fix else "no fix-up line", ("; " + err[0][-45:]) if err else ""))
