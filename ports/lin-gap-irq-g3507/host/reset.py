#!/usr/bin/env python3
"""Reset the LP-MSPM0G3507 through its probe with frl's OpenOCD helper; writes nothing to flash. Usage: reset.py <probe serial>"""
import sys, pathlib
repo = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(repo / "tools" / "frl"))
import ops, target   # noqa: E402
b = ops.board_route("mspm0g3507")
rc, out = target.run(b, sys.argv[1], ["mspm0_board_reset"], halt_ok=False)
print("reset rc=%s" % rc)
