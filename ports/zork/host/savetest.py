#!/usr/bin/env python3
"""Send `save` and `restore` to the running board and print what the game answers (the board build does not support either).
  python3 tools/frl/lock.py exec --serial <probe serial> -- python3 ports/zork/host/savetest.py"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zork_host as z
c = z.Console()
c.send(""); c.read_record(timeout=10)            # an empty line: the game answers and prompts again
for cmd in ("save", "restore", "score"):
    c.send(cmd); text, rec = c.read_record(timeout=10)
    print(">" + cmd + "\n" + z.normalise(text).strip() + "\n[status " + rec.split("|", 6)[6].strip() + "]\n")
