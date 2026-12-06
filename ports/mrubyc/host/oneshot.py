#!/usr/bin/env python3
"""Run one Ruby file on the board (restart, send bytecode, run, print the output and the D record):  oneshot.py file.rb [more.rb]
Run under `python3 tools/frl/lock.py exec --serial <probe serial> --`."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mrubyc_host as h
from console import Console
con = Console(); con.drain(0.3)
mrbs = []
for i, f in enumerate(sys.argv[1:]):
    mrbs.append(h.compile_src(open(f).read(), "/tmp/oneshot%d" % i))
out, d, abort, n = h.run_group(con, mrbs, 60)
print(out, end=""); print("D:", d, "abort:", abort, "bytes:", n)
