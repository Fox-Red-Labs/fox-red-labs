#!/usr/bin/env python3
"""Sets the busy-system image's feature mask through the debugger, between start-up and main: reset and halt, run to main (the C start-up has then copied
.data), write the word fr_busy_mask, let the CPU go. The image then runs with that mask without a reflash.
  busy_mask.py <probe serial> <image.out> <mask>      exit status 0 when the word read back equals the mask"""
import os, re, subprocess, sys
probe, img, mask = sys.argv[1], sys.argv[2], int(sys.argv[3], 0)
here = os.path.dirname(os.path.abspath(__file__)); repo = os.path.abspath(os.path.join(here, "../../../.."))
def tool(*a):
    r = subprocess.run(list(a), capture_output=True, text=True)
    if r.returncode or not r.stdout.strip(): sys.exit(f"busy_mask: {' '.join(a[:3])} failed: {r.stderr.strip()[:200]}")
    return r.stdout.strip()
ocd = tool(sys.executable, os.path.join(repo, "tools/frl/toolpath.py"), "openocd")
nm = os.path.join(os.path.dirname(tool(sys.executable, os.path.join(repo, "tools/frl/toolpath.py"), "ticlang")), "tiarmnm")
syms = {l.split()[2]: int(l.split()[0], 16) for l in tool(nm, img).split("\n") if len(l.split()) == 3}
main, word = syms["main"] & ~1, syms["fr_busy_mask"]
root = os.path.dirname(os.path.dirname(ocd))
a = [ocd, "-s", os.path.join(root, "openocd/scripts"), "-c", "gdb_port disabled", "-c", "tcl_port disabled", "-c", "telnet_port disabled", "-f", "interface/xds110.cfg",
     "-c", f"adapter serial {probe}", "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg", "-c", "init",
     "-c", "reset halt", "-c", f"bp 0x{main:x} 2 hw", "-c", "resume", "-c", "wait_halt 5000",
     "-c", f"mww 0x{word:x} 0x{mask:x}", "-c", f"echo \"READBACK [mdw 0x{word:x} 1]\"", "-c", f"rbp 0x{main:x}", "-c", "resume", "-c", "sleep 50", "-c", "shutdown"]
r = subprocess.run(a, capture_output=True, text=True); txt = r.stdout + r.stderr
m = re.search(r"READBACK 0x[0-9a-f]+: ([0-9a-f]{8})", txt)
if r.returncode or not m or int(m.group(1), 16) != mask:
    sys.exit(f"busy_mask: the mask word did not read back as 0x{mask:x} (status {r.returncode}): {txt.strip()[-300:]}")
print(f"mask 0x{mask:08x} written at 0x{word:08x}, read back")
