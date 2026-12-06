#!/usr/bin/env python3
"""Same heap-fill as the proof, on an image built without the added line (NOPATCH=1): shows what Kilo does when malloc fails.
  nopatch_limit.py <image.out> <baud> <log>"""
import os, re, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kilo_host as H
img, baud, log = sys.argv[1], int(sys.argv[2]), sys.argv[3]
subprocess.run([H.DSFLASH, img], check=True)
s = H.Session(baud); F = H.numbered_file(60, 40); s.load(F); s.restart()
out = open(log, "w"); k = 0; res = "no failure after 600 Enters"
for k in range(600):
    try:
        s.t.write(H.ENTER); s.t.wait_refresh(1, timeout=3)
    except TimeoutError:
        res = "editor stopped answering after %d Enters" % k; break
    if s.t.fault: res = "HARDFAULT after %d Enters" % k; break
st = None
try: st = s.stats()
except Exception as e: st = "no stats reply (%s)" % type(e).__name__
tail = bytes(s.t.raw[-64:]).decode("latin1")
print(res, "| stats:", st, "| last bytes:", repr(tail), file=out); print(res, st)
