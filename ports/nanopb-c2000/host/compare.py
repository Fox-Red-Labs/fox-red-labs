#!/usr/bin/env python3
"""Compare a board run log with the Mac output, line by line.
  python3 host/compare.py logs/host-output.txt logs/run1.txt
Board log lines start with the Mac's seconds since the reset; that prefix is removed. The lines compared are the ones the Mac also prints:
ENC, DEC, REJECT, SKIP, ok, FAIL, the '---' headings, the NANOPB CHECK line and the LIMIT line (a known difference: shown, and counted as a difference). READY, IDLE, TIME and banner lines are board only.
Prints the count of equal lines and every difference; exit 0 only if there is none (the LIMIT line is printed as a known difference, not counted)."""
import re, sys
KEYS = ("ENC ", "DEC ", "REJECT ", "SKIP ", "ok   ", "FAIL ", "--- ", "NANOPB CHECK:", "LIMIT ")
def lines(path, board):
    out = []
    for l in open(path, encoding="latin1").read().splitlines():
        if board: l = re.sub(r"^\s*\d+\.\d+ ", "", l)
        if l.startswith(KEYS): out.append(l)
    return out
host, board = lines(sys.argv[1], False), lines(sys.argv[2], True)
diff = known = 0
for i in range(max(len(host), len(board))):
    h = host[i] if i < len(host) else "(missing)"; b = board[i] if i < len(board) else "(missing)"
    if h.startswith("LIMIT ") or b.startswith("LIMIT "):
        known += 1; print("KNOWN DIFFERENCE (line %d)\n  mac  : %s\n  board: %s" % (i + 1, h[:300], b[:300])); continue
    if h != b:
        diff += 1; print("DIFF line %d\n  mac  : %s\n  board: %s" % (i + 1, h[:300], b[:300]))
print("compared %d Mac lines with %d board lines: %d equal, %d different, %d known difference" % (len(host), len(board), len(host) - diff - known if len(host) == len(board) else -1, diff, known))
print("ENC lines equal:", [l for l in host if l.startswith("ENC ")] == [l for l in board if l.startswith("ENC ")])
print("DEC lines equal:", [l for l in host if l.startswith("DEC ")] == [l for l in board if l.startswith("DEC ")])
print("REJECT lines equal:", [l for l in host if l.startswith("REJECT ")] == [l for l in board if l.startswith("REJECT ")])
sys.exit(0 if diff == 0 else 1)
