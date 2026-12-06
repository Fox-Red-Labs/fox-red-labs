#!/usr/bin/env python3
"""Drive Kilo on the LP-MSPM0L2228 as a VT100 terminal over the probe's serial port and check what it does.

  kilo_host.py run <image.out> <baud> <log-prefix> [--quick]

Flashes the image (DSLite), then plays an 80 by 24 terminal (term.py): it answers Kilo's cursor-position queries, types text, moves the
cursor, deletes, splits and joins lines, searches (Ctrl-F), saves (Ctrl-S) and quits (Ctrl-Q), and checks each step two ways:
the screen rebuilt from the escape sequences the board sent, and the bytes of the saved file read back over the UART with the port's
debug command (0x00 D). Then the limit tests: a file that fills the heap, one that fills the RAM file, one that does not load whole.
`--quick` runs only the first group, for a slow baud rate. Run under `python3 tools/frl/lock.py exec --serial <probe serial> --`.
"""
import json, os, re, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from term import Term

HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
DSFLASH = os.path.join(REPO, "mspm0l2228", "bench", "dsflash.sh")
CTRL_F, CTRL_S, CTRL_Q, ENTER, BS, TAB, ESC = "\x06", "\x13", "\x11", "\r", "\x7f", "\t", "\x1b"
UP, DOWN, RIGHT, LEFT = ESC + "[A", ESC + "[B", ESC + "[C", ESC + "[D"
HOME, END, DEL, PGUP, PGDN = ESC + "[H", ESC + "[F", ESC + "[3~", ESC + "[5~", ESC + "[6~"

RESULTS = []          # (name, ok, detail)


def check(name, ok, detail=""):
    RESULTS.append((name, bool(ok), detail)); print("%s %s %s" % ("PASS" if ok else "FAIL", name, detail if not ok else ""), flush=True)
    return ok


class Session:
    def __init__(self, baud):
        self.t = Term(baud); self.baud = baud
        self.sync()

    def sync(self):
        """Restart the editor on the board and wait for its first redraw; the screen starts empty."""
        t = self.t; t.settle(0.3)
        t.cmdq.clear(); t.write("\x00X\n"); end = time.monotonic() + 10
        while not t.cmdq: t.pump(0.1); assert time.monotonic() < end, "no reply to restart"
        t.screen.__init__(t.write); t.cmdq.clear()
        t.wait_refresh(1)

    def restart(self):
        """The editor's own exit and restart: a debug restart that keeps the RAM file."""
        self.sync()

    def rows(self): return self.t.screen.text()
    def body(self): return self.rows()[:22]
    def status(self): return self.rows()[22]
    def msg(self): return self.rows()[23]
    def cursor(self): return (self.t.screen.r, self.t.screen.c)
    def stats(self):
        v = self.t.command("S").split()
        k = ["total", "used", "free", "largest", "min_free", "fails", "stack_free", "file_len", "file_cap", "refused", "truncated"]
        return dict(zip(k, map(int, v)))
    def dump(self):
        r = self.t.command("D", timeout=30).split(" ")
        n = int(r[0]); return bytes.fromhex(r[1]) if n else b""
    def load(self, data):
        r = self.t.command("L", data=data.hex()).split(); return int(r[0]), int(r[1])
    def key(self, k): self.t.key(k)
    def type(self, text, batch=1):
        self.t.keys([c for c in text], batch)
    def quit_all(self):
        """Ctrl-Q until the editor exits; returns when its exit marker arrived and it has redrawn."""
        for _ in range(4):
            self.t.cmdq.clear(); self.t.write(CTRL_Q)
            end = time.monotonic() + 5
            while time.monotonic() < end and not self.t.cmdq: self.t.pump(0.1)
            if self.t.cmdq and self.t.cmdq[0].startswith("Q"):
                self.t.cmdq.clear(); self.t.screen.__init__(self.t.write); self.t.wait_refresh(1); return True
            self.t.wait_refresh(1) if self.t.screen.refreshes < 0 else None
        return False


def hardfault(s):
    return s.t.fault


def group_basic(s):
    t = s.t
    v = t.command("V"); check("identity_reply", v.startswith("kilo-port 1 baud=%d" % s.baud), v)
    ready = int(re.search(r"ready_ms=(\d+)", v).group(1)); check("ready_ms_reported", ready > 0, "ready_ms=%d" % ready)
    b = s.body()
    check("boot_screen_empty_file", "Kilo editor" in b[7] and all(r == "~" or "Kilo" in r for r in b), b[7])
    check("boot_status_bar", s.status().startswith("notes.txt - 0 lines") and s.status().endswith("1/0") and len(s.status()) == 80, repr(s.status()))
    check("boot_help_message", s.msg().startswith("HELP: Ctrl-S = save | Ctrl-Q = quit | Ctrl-F = find"), s.msg())
    # --- typing, three lines
    s.type("Hello Kilo"); s.key(ENTER); s.type("second line"); s.key(ENTER); s.type("third")
    b = s.body()
    check("type_three_lines", b[:3] == ["Hello Kilo", "second line", "third"] and b[3] == "~", b[:4])
    check("type_status_modified", "3 lines (modified)" in s.status() and s.status().endswith("3/3"), s.status())
    check("type_cursor", s.cursor() == (2, 5), s.cursor())
    # --- cursor movement (Kilo 0.0.1 has no Home or End: its key reader returns them and the editor inserts them as characters, so they are not used)
    s.key(UP); c1 = s.cursor(); [s.key(LEFT) for _ in range(3)]; c2 = s.cursor()
    s.key(RIGHT); c3 = s.cursor(); s.key(DOWN); c4 = s.cursor(); s.key(RIGHT); s.key(RIGHT); c5 = s.cursor()
    check("cursor_moves", (c1, c2, c3, c4, c5) == ((1, 5), (1, 2), (1, 3), (2, 3), (2, 5)), (c1, c2, c3, c4, c5))
    # --- edit in the middle: line 2, column 7, type XY, Backspace removes Y, Enter splits, Backspace at column 0 joins
    s.key(UP); [s.key(LEFT) for _ in range(5)]
    for _ in range(7): s.key(RIGHT)
    s.type("XY"); b = s.body()
    check("insert_in_line", b[1] == "second XYline", b[1])
    s.key(BS); check("backspace", s.body()[1] == "second Xline", s.body()[1])
    s.key(ENTER); b = s.body()
    check("enter_splits_line", b[:4] == ["Hello Kilo", "second X", "line", "third"] and s.cursor() == (2, 0), (b[:4], s.cursor()))
    s.key(BS); b = s.body()
    check("backspace_joins_lines", b[:3] == ["Hello Kilo", "second Xline", "third"] and s.cursor() == (1, 8), (b[:3], s.cursor()))
    s.key(DOWN); s.key(TAB); s.type("x")
    check("tab_rendered", s.body()[2] == "third  x" and s.cursor() == (2, 8), (s.body()[2], s.cursor()))   # Kilo's own tab stops fall on columns 7, 15, ...
    # --- search
    s.key(CTRL_F); s.type("line")
    check("search_prompt", s.msg().startswith("Search: line"), s.msg())
    check("search_finds_match", s.cursor() == (0, 8) and s.body()[0] == "second Xline", (s.cursor(), s.body()[0]))
    s.key(ENTER); check("search_enter_leaves", not s.msg().startswith("Search"), s.msg())
    s.key(CTRL_F); s.type("zzz"); c = s.cursor(); m = s.msg(); s.key(ESC)
    check("search_no_match_stays_and_esc_restores", c == (0, 8) and m.startswith("Search: zzz") and s.cursor() == (0, 8) and not s.msg().startswith("Search"), (c, m, s.cursor()))
    # --- save and read back
    s.key(CTRL_S); want = b"Hello Kilo\nsecond Xline\nthird\tx\n"
    check("save_message", re.match(r"%d bytes written on disk" % len(want), s.msg()) is not None, s.msg())
    got = s.dump(); check("save_bytes_readback", got == want, (got, want))
    check("save_clears_modified", "(modified)" not in s.status(), s.status())
    # --- quit warning, exit, and the saved file opens again
    s.type("q"); t.cmdq.clear(); s.key(CTRL_Q)
    check("quit_warning", s.msg().startswith("WARNING!!! File has unsaved changes. Press Ctrl-Q 3 more times"), s.msg())
    s.key(CTRL_Q); s.key(CTRL_Q)
    ok = s.quit_all(); check("quit_exits_after_warnings", ok)
    b = s.body(); check("reopen_saved_file", b[:3] == ["Hello Kilo", "second Xline", "third  x"] and "3 lines" in s.status() and "(modified)" not in s.status(), (b[:3], s.status()))
    check("file_unchanged_by_unsaved_edit", s.dump() == want)
    s.key(CTRL_Q) if False else None
    t.cmdq.clear(); t.write(CTRL_Q); end = time.monotonic() + 5
    while not t.cmdq and time.monotonic() < end: t.pump(0.1)
    check("clean_quit_is_immediate", bool(t.cmdq) and t.cmdq[0] == "Q 0", t.cmdq)
    t.cmdq.clear(); t.screen.__init__(t.write); t.wait_refresh(1)
    # --- a long line scrolls sideways
    s.key(DOWN); s.key(DOWN); s.key(DOWN); s.type("L" * 90, batch=10)
    r = s.body()[3]; check("long_line_scrolls", s.cursor()[1] == 79 and len(r) >= 79 and r.endswith("L" * 20), (s.cursor(), len(r)))
    check("no_hardfault_basic", not hardfault(s))
    check("never_failed_malloc_basic", s.stats()["fails"] == 0, s.stats())


def numbered_file(n, width):
    lines = []
    for i in range(n):
        base = "line %03d: " % i
        lines.append((base + "the quick brown fox jumps over the lazy dog " * 4)[:width])
    return ("\n".join(lines) + "\n").encode()


def group_files(s):
    t = s.t
    # --- open a larger file, page down and up
    F = numbered_file(60, 40); n, over = s.load(F); check("file_loaded_by_debug", n == len(F) and not over, (n, over))
    s.restart(); b = s.body()
    check("open_60_line_file", b[0].startswith("line 000: the quick") and b[21].startswith("line 021:") and "60 lines" in s.status(), (b[0], b[21], s.status()))
    s.key(PGDN); c = s.cursor(); b = s.body()
    check("page_down", b[0].startswith("line 021") or b[0].startswith("line 022"), (b[0], c))
    s.key(PGDN); s.key(PGDN); b = s.body(); check("page_down_to_end", "line 059" in " ".join(b), b[:3])
    s.key(PGUP); s.key(PGUP); s.key(PGUP); s.key(PGUP); check("page_up_to_top", s.body()[0].startswith("line 000"), s.body()[0])
    # --- search in a big file jumps to the match
    s.key(CTRL_F); s.type("line 045"); b = s.body()
    check("search_big_file", b[0].startswith("line 045:") and s.cursor()[0] == 0, (b[0], s.cursor()))
    s.key(ENTER)
    # --- high-water mark for a stated file size, after an edit and a save
    s.type("Z"); s.key(CTRL_S); st = s.stats()
    L = F.split(b"\n"); L[45] = b"Z" + L[45]
    check("save_big_file_bytes", s.dump() == b"\n".join(L), len(s.dump()))
    s.high = {"file_bytes": len(F), "lines": 60, "used": st["used"], "high_water": st["total"] - st["min_free"], "total": st["total"]}
    check("heap_high_water_reported", st["fails"] == 0, s.high)
    # --- heap full: Enter at the top of the file until the editor refuses
    s.sync(); F2 = numbered_file(60, 40); s.load(F2); s.restart()
    st = s.stats(); s.high2 = st
    base = 60; k = 0; refused = False
    while k < 4000:
        g = s.t.screen.refreshes; s.t.write(ENTER); s.t.wait_refresh(1)
        if s.msg().startswith("Out of memory"): refused = True; break
        k += 1
    st1 = s.stats()
    check("heap_fills_and_editor_reports", refused and "Out of memory" in s.msg(), (k, s.msg()))
    check("no_malloc_failure_at_limit", st1["fails"] == 0 and st1["refused"] >= 1, st1)
    lines_now = int(re.search(r"(\d+) lines", s.status()).group(1)); check("accepted_enters_counted", lines_now == base + k, (lines_now, base, k))
    for _ in range(3): s.t.write(ENTER); s.t.wait_refresh(1)
    check("still_refuses_and_runs", s.msg().startswith("Out of memory") and s.stats()["refused"] >= 4 and not hardfault(s))
    pos = lambda: int(re.search(r"(\d+)/\d+$", s.status()).group(1))
    p0 = pos(); s.key(DOWN); p1 = s.key(UP) or pos()
    check("cursor_moves_at_limit", p0 + 0 == p1 and pos() == p0 and s.msg().startswith("Out of memory"), (p0, p1, s.msg()))
    s.s_limit = {"extra_rows": k, "heap_used": st1["used"], "largest_free": st1["largest"], "free_total": st1["free"]}
    # delete empty lines to make room (cursor sits on the first text line after k Enters)
    d = 0
    for _ in range(20): s.key(BS); d += 1
    check("delete_works_at_limit", int(re.search(r"(\d+) lines", s.status()).group(1)) == base + k - d, s.status())
    r0 = s.stats()["refused"]; n0 = int(re.search(r"(\d+) lines", s.status()).group(1)); s.key(ENTER)
    check("enter_works_again_after_delete", s.stats()["refused"] == r0 and int(re.search(r"(\d+) lines", s.status()).group(1)) == n0 + 1, (r0, s.stats()["refused"]))
    s.key(BS)
    s.type("Z"); s.key(CTRL_S)
    want = b"\n" * (k - d) + b"Z" + F2
    got = s.dump(); check("save_after_limit_bytes", got == want, (len(got), len(want)))
    check("save_after_limit_message", "bytes written on disk" in s.msg(), s.msg())
    check("never_failed_malloc_limit", s.stats()["fails"] == 0, s.stats())
    # --- the RAM file is full: a 4,096-byte file (the RAM file's size) takes one more character; Ctrl-S must refuse and leave the old file alone
    s.sync(); big = ((b"A" * 127) + b"\n") * 32; s.load(big); s.restart()
    check("open_full_size_file", "32 lines" in s.status() and s.stats()["truncated"] == 0, s.status())
    s.type("B"); s.key(CTRL_S); check("save_too_big_reports_error", s.msg().startswith("Can't save! I/O error"), s.msg())
    check("save_too_big_keeps_old_file", s.dump() == big, len(s.dump()))
    s.key(BS); s.key(CTRL_S); check("save_after_undo_works", "4096 bytes written on disk" in s.msg() and s.dump() == big, s.msg())
    s.type("B"); s.key(CTRL_S); check("editor_runs_after_save_error", s.msg().startswith("Can't save") and not hardfault(s))
    # --- a file that does not load whole (2,048 two-byte lines): the editor shows the part that fits and refuses to save it over the file
    s.sync(); tiny = b"a\n" * 2048; s.load(tiny); s.restart()
    st = s.stats(); m = int(re.search(r"(\d+) lines", s.status()).group(1))
    check("too_big_file_loads_part", st["truncated"] == 1 and 0 < m < 2048, (st["truncated"], m))
    s.type("q"); s.key(CTRL_S); check("too_big_file_save_refused", s.msg().startswith("Not saved"), s.msg())
    check("too_big_file_file_intact", s.dump() == tiny)
    check("no_hardfault_files", not hardfault(s) and s.stats()["fails"] == 0, s.stats())
    s.tiny_rows = m


def largest_file(s, width):
    """Largest file (bytes, lines of `width` characters) that loads whole and still takes an edit."""
    best = None; lo = 512; hi = 4096
    def ok(nbytes):
        lines = max(1, nbytes // (width + 1)); F = numbered_file(lines, width); s.sync(); n, over = s.load(F)
        if over: return False
        s.restart(); st = s.stats()
        if st["truncated"]: return False
        s.type("Z"); m = s.msg()
        return not m.startswith("Out of memory") and s.body()[0].startswith("Zline") and st["fails"] == 0
    while lo <= hi:
        mid = (lo + hi) // 2 // (width + 1) * (width + 1)
        if mid < width + 1: break
        if ok(mid): best = mid; lo = mid + (width + 1)
        else: hi = mid - (width + 1)
    return best


def group_timing(s):
    """Redraw and key times measured on the chip with the 32 MHz SysTick (posix.c): a full screen of text, 40 keys."""
    t = s.t
    F = numbered_file(50, 70); s.sync(); s.load(F); s.restart(); assert s.stats()['truncated'] == 0
    t.command("C"); keys = ["a"] * 20 + [DOWN] * 10 + [UP] * 10
    s.t.keys(keys, 1)
    r = [int(x) for x in t.command("T").split()]
    n, sumF, maxF, sumE, maxE, sumB, maxB = r
    check("timing_samples", n >= 30, r)
    out = {"redraws": n, "first_byte_us": round(sumF / n / 32, 1), "first_byte_max_us": round(maxF / 32, 1), "redraw_us": round(sumE / n / 32, 1),
           "redraw_max_us": round(maxE / 32, 1), "bytes_per_redraw": round(sumB / n, 1), "bytes_max": maxB}
    out["wire_us_expected"] = round(out["bytes_per_redraw"] * 10 / s.baud * 1e6, 1)
    return out


def run(image, baud, prefix, quick):
    t0 = time.monotonic()
    r = subprocess.run([DSFLASH, image], capture_output=True, text=True)
    check("flash_image", r.returncode == 0, r.stdout[-200:] + r.stderr[-200:]); flash_s = time.monotonic() - t0
    s = Session(baud); info = {"baud": baud, "flash_s": round(flash_s, 1)}
    # clock: board milliseconds against the host's clock over ~8 s
    a = s.t.command("M").split(); h0 = time.monotonic(); time.sleep(8); b = s.t.command("M").split(); h1 = time.monotonic()
    ms = int(b[0]) - int(a[0]); host = (h1 - h0) * 1000
    info["clock_ratio"] = round(ms / host, 5); info["clock_off_percent"] = round((ms / host - 1) * 100, 3)     # reported, not a pass or fail: the board's 32 MHz oscillator is not trimmed to the host's clock
    s.t.screen.__init__(s.t.write)
    s.sync()
    group_basic(s)
    if not quick:
        group_files(s); info["high_water"] = s.high; info["limit"] = s.s_limit
        info["tiny_rows_loaded"] = s.tiny_rows
        info["largest_40"] = largest_file(s, 39); info["largest_80"] = largest_file(s, 79)
        check("largest_file_found", info["largest_40"] and info["largest_80"], (info["largest_40"], info["largest_80"]))
    info["timing"] = group_timing(s)
    info["stats_end"] = s.stats()
    info["version"] = s.t.command("V")
    passed = sum(1 for _, ok, _ in RESULTS if ok); total = len(RESULTS)
    info.update({"passed": passed, "total": total, "failed": [n for n, ok, _ in RESULTS if not ok]})
    json.dump({"info": info, "checks": [{"name": n, "ok": ok, "detail": str(d)[:200]} for n, ok, d in RESULTS]}, open(prefix + "-summary.json", "w"), indent=1)
    print("RESULT %d of %d checks pass" % (passed, total)); print(json.dumps(info))
    return 0 if passed == total else 1


if __name__ == "__main__":
    if len(sys.argv) >= 5 and sys.argv[1] == "run":
        sys.exit(run(sys.argv[2], int(sys.argv[3]), sys.argv[4], "--quick" in sys.argv))
    print(__doc__); sys.exit(2)
