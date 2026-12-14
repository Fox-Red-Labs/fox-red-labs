#!/usr/bin/env python3
"""Write the "# flash tool programming" marker into a capture log at the moment frl's OpenOCD starts the programming session.
  flashmark.py <log> <needle> [seconds]   polls the process list (20 ms) for an openocd or DSLite process whose command line holds <needle> (the image path:
  OpenOCD's programming session is the one that carries "program {<image>} verify"; frl's second write path runs DSLite), appends the marker line to <log> once, and exits. Exits quietly after
  [seconds] (default 240) when no such process shows up. Run it in the background and stop it by its PID.
Why here: frl prints nothing until it is done, and under tools/frl/lock.py exec its own lock record is not written (nested lock), so the process list is the one
observable moment that comes after the tool's identity checks and before the old image is halted. See examples/logcut.py for how the marker is used."""
import subprocess, sys, time

log, needle = sys.argv[1], sys.argv[2]
limit = time.time() + (float(sys.argv[3]) if len(sys.argv) > 3 else 240)
while time.time() < limit:
    out = subprocess.run(["ps", "-axo", "args="], capture_output=True, text=True).stdout
    if any(needle in l and (("openocd" in l and "program" in l) or "dslite" in l.lower()) for l in out.splitlines()):
        with open(log, "ab", buffering=0) as f:
            f.write(b"# flash tool programming (frl's OpenOCD programming session started; the core is halted a moment later)\n")
        break
    time.sleep(0.02)
