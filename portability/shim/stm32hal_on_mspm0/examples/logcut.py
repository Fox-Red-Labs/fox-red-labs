"""Shared helpers for the check_logs*.py scripts (import with the folder on sys.path).
 after_marker(rows): the capture opens before the flash, so the lines above the cut belong to the image that was on the board before.
   Periodic checks (toggle intervals) call this so a previous image's lines cannot satisfy them.
 The cut, newest format first (2026-12-12):
   "# flash tool started"      written by the runner immediately before the flash tool runs.
   "# flash tool programming"  written by the runner at the moment the tool has the core halted: run.sh's DSLite branch writes it when DSLite prints "Loading Program:"
                               (the target is connected and halted then), the frl branch (OpenOCD) when examples/flashmark.py sees the OpenOCD process that holds the
                               "program <image> verify" command start (the tool's identity checks, which reset the old image, are over by then; OpenOCD halts
                               the core about a second later, so the old image may still print for that second, which is why the cut is not the "started" line).
   "# flash tool returned"     written after the tool exits (the older cut). The new image has been running since the tool's last reset, so a program that prints
                               only at start prints ABOVE this line: that is why it cannot be the cut when the programming marker exists.
 With a "programming" marker after the last "started" marker, the graded rows are those after the programming marker: the core is halted from there until the
 tool's final reset, so everything printed later is the new image (erase, program and verify take seconds on every board). I did not cut at the first boot line after
 "started": the old image's own boot lines can come after "started" (the tool's attach resets it; G3519 st_rtc_calendar printed two "BSP trace open" 0.1 and 0.6 s after the
 old toggles stopped), and not every graded image prints a boot line (st_uart_printf, cm_systick print none).
 A log with a "returned" marker but no "programming" marker (every log before 2026-12-12) keeps the old cut: the rows after the last "returned" marker.
 The runner's own "# flash tool ..." lines are not rows: after_marker leaves them out.
 Verdict: the checkers print one line per log and now also keep the exit status: 1 when any log printed FAIL (or UNEXPECTED), so a caller's `|| FAILED=1` can fire."""
import sys

MARKER = "# flash tool returned"
STARTED = "# flash tool started"
PROGRAMMING = "# flash tool programming"
_TOOL = "# flash tool "


def cut_index(rows):
    """Index of the line after which the new image's rows begin, or None when the log has no marker. The programming marker counts only when it follows a started marker."""
    started = [i for i, l in enumerate(rows) if l.startswith(STARTED)]
    if started:
        prog = [i for i, l in enumerate(rows) if l.startswith(PROGRAMMING) and i > started[-1]]
        if prog:
            return prog[-1]
    idx = [i for i, l in enumerate(rows) if l.startswith(MARKER)]
    return idx[-1] if idx else None


def after_marker(rows):
    i = cut_index(rows)
    return rows if i is None else [l for l in rows[i + 1:] if not l.startswith(_TOOL)]


def only_new_image(V, path, rows, allow_empty=False):
    """The rows after the flash marker, or None after printing a FAIL line (and marking the verdict) when they cannot be judged:
    no marker (the capture's two images cannot be told apart) or nothing after it (the new image printed nothing, so every line above is the old image's)."""
    if cut_index(rows) is None:
        print(f"{path}: FAIL no '{MARKER}' line, so the new image's lines cannot be told from the previous image's"); V.fail(); return None
    new = after_marker(rows)
    if not allow_empty and not any(l.strip() for l in new):
        print(f"{path}: FAIL the new image printed nothing after the flash (the lines above the marker are the previous image's)"); V.fail(); return None
    return new


class Verdict:
    def __init__(self): self.bad = False
    def __call__(self, ok):
        if not ok: self.bad = True
        return "PASS" if ok else "FAIL"
    def fail(self): self.bad = True
    def exit(self): sys.exit(1 if self.bad else 0)
