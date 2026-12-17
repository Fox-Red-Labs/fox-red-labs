#!/usr/bin/env python3
"""Compare a board run log with the Mac output, line by line.
  python3 host/compare.py logs/host-output.txt logs/run1.txt
Board log lines start with the Mac's seconds since the reset; that prefix is removed. Compared: the check lines (ok, FAIL), the FRM frame lines,
the '---' headings, LINKSUM, PEAK, the first line and the CANARD CHECK line. Board only and not compared: INFO, TIME, BOARD, IDLE and the banner.
Prints every difference and the counts; exit 0 only if there is none."""
import re, sys
KEYS = ("ok   ", "FAIL ", "FRM ", "--- ", "LINKSUM", "PEAK", "CANARD CHECK:", "libcanard v")
def lines(path, board):
    out = []
    for l in open(path, encoding="latin1").read().splitlines():
        if board: l = re.sub(r"^\s*\d+\.\d+ ", "", l)
        if l.startswith(KEYS): out.append(l)
    return out
host, board = lines(sys.argv[1], False), lines(sys.argv[2], True)
diff = 0
for i in range(max(len(host), len(board))):
    h = host[i] if i < len(host) else "(missing)"; b = board[i] if i < len(board) else "(missing)"
    if h != b:
        diff += 1; print("DIFF line %d\n  mac  : %s\n  board: %s" % (i + 1, h[:240], b[:240]))
def chk(ls): return [l for l in ls if l.startswith(("ok   ", "FAIL "))]
hc, bc = chk(host), chk(board)
same_checks = sum(1 for h, b in zip(hc, bc) if h == b)
print("compared %d Mac lines with %d board lines: %d equal, %d different" % (len(host), len(board), min(len(host), len(board)) - diff if len(host) == len(board) else -1, diff))
print("check lines (ok or FAIL): Mac %d, board %d, equal %d" % (len(hc), len(bc), same_checks))
print("FRM lines equal:", [l for l in host if l.startswith("FRM ")] == [l for l in board if l.startswith("FRM ")])
sys.exit(0 if diff == 0 else 1)
