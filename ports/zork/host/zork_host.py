#!/usr/bin/env python3
"""Drive Zork I on the LP-MSPM0L2228 over its console and compare the transcript with the Mac's reference run.

  zork_host.py ref  <mojozork-ref> <story> <script> <out-prefix>      run the UNMODIFIED mojozork on the Mac with the script
  zork_host.py run  <zork.out> <script> <ref-transcript> <log-prefix>  flash the board, play the script over the UART, compare

Run the `run` mode under the probe lock:
  python3 tools/frl/lock.py exec --serial <probe serial> -- python3 ports/zork/host/zork_host.py run ...

The board sends, before each wait for a command, a status record: a line that starts with byte 0x01 (see board/zmain.inc). The
game text with those lines removed is what is compared. The script's last two lines (quit, y) are sent after the LCD memory is
read back through the debug probe, because that read happens while the game waits for a command."""
import csv, fcntl, os, re, select, struct, subprocess, sys, termios, time, difflib, statistics

PORT = os.environ.get("CONSOLE_PORT") or "/dev/cu.usbmodem%s1" % os.environ.get("PROBE_SERIAL", "<probe serial>")   # the probe's first serial port; set PROBE_SERIAL or CONSOLE_PORT
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
DSFLASH = os.path.join(REPO, "mspm0l2228", "bench", "dsflash.sh")
DSREAD = os.path.join(REPO, "mspm0l2228", "bench", "dsread.sh")
LCDM = 0x40071140                           # LCD memory registers LCDM[0..63] (SDK hw_lcd.h: LCD base 0x40070000 + 0x1140)

# the LCD map of the board: segment lines of the four pins of each of the six positions, and TI's digit table (see board/board.c)
PINS = [[58, 57, 56, 55], [36, 37, 38, 18], [19, 20, 23, 39], [40, 41, 54, 53], [52, 51, 50, 49], [48, 47, 46, 45]]
DIGIT = [[7, 9, 8, 10], [0, 0, 0, 10], [3, 10, 0, 12], [1, 10, 0, 14], [4, 2, 0, 14], [5, 10, 1, 0], [7, 10, 0, 6], [0, 8, 0, 10], [7, 10, 0, 14], [5, 10, 0, 14], [0, 0, 0, 0]]


def decode_lcd(words):
    """LCDM bytes -> the six characters shown ('?' when a position matches no digit)."""
    mem = b"".join(struct.pack("<I", w) for w in words)
    out = ""
    for pos in PINS:
        nib = [((mem[p // 2] >> 4) if p % 2 else (mem[p // 2] & 0x0F)) for p in pos]
        m = [i for i, d in enumerate(DIGIT) if d == nib]
        out += (" " if m == [10] else str(m[0])) if m else "?"
    return out


def normalise(text):
    text = re.sub(r"\x01[^\n]*\n", "", text)                               # board status records
    text = re.sub(r"#script [^\n]*\n", "", text)                           # mojozork script-mode lines that only the Mac prints
    text = re.sub(r"\*\*\* (Running|Done running) script[^\n]*\n", "", text)
    return text.replace("\r", "")


def commands(path):
    return [l.rstrip("\n") for l in open(path) if l.strip()]


def mode_ref(exe, story, script, prefix):
    r = subprocess.run([exe, story, script], stdin=subprocess.DEVNULL, capture_output=True)
    open(prefix + ".txt", "wb").write(r.stdout)
    open(prefix + ".stderr.txt", "wb").write(r.stderr)
    print("reference run: exit %d, %d bytes of transcript" % (r.returncode, len(r.stdout)))
    # the same script without quit/y: the interpreter stops at end of input and prints how many instructions it ran
    cmds = commands(script)[:-2]
    open(prefix + "-noquit-script.txt", "w").write("\n".join(cmds) + "\n")
    r = subprocess.run([exe, story, prefix + "-noquit-script.txt"], stdin=subprocess.DEVNULL, capture_output=True)
    m = re.search(rb"(\d+) instructions run", r.stderr)
    open(prefix + "-instructions.txt", "w").write("%d\n" % int(m.group(1)))
    print("instructions the Mac ran up to the last command: %s" % m.group(1).decode())


class Console:
    def __init__(self):
        self.fd = os.open(PORT, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)   # held open for the whole run (a baud set by stty reverts on close)
        a = termios.tcgetattr(self.fd); a[0] = 0; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0
        termios.tcsetattr(self.fd, termios.TCSANOW, a); fcntl.ioctl(self.fd, 0x80045402, struct.pack("i", 115200))
        self.buf = b""

    def send(self, line):
        os.write(self.fd, (line + "\n").encode())

    def read_record(self, timeout=60):
        """Read until the next complete status record (0x01 S|...); returns (text before it, record fields)."""
        end = time.monotonic() + timeout
        while True:
            m = re.search(rb"\x01S\|([^\n]*)\n", self.buf)
            if m:
                text, rec = self.buf[:m.start()], m.group(1).decode("latin1")
                self.buf = self.buf[m.end():]
                return text.decode("latin1"), rec
            m = re.search(rb"\x01E\|([^\n]*)\n", self.buf)
            if m:
                raise RuntimeError("board reported an error: " + m.group(1).decode("latin1"))
            left = end - time.monotonic()
            if left <= 0:
                raise TimeoutError("no status record; last bytes: %r" % self.buf[-200:])
            if select.select([self.fd], [], [], min(left, 0.5))[0]:
                try:
                    self.buf += os.read(self.fd, 4096)
                except BlockingIOError:
                    pass

    def read_until(self, pat, timeout=30):
        end = time.monotonic() + timeout
        while pat not in self.buf:
            if time.monotonic() > end:
                raise TimeoutError("did not see %r; got %r" % (pat, self.buf[-200:]))
            if select.select([self.fd], [], [], 0.3)[0]:
                try:
                    self.buf += os.read(self.fd, 4096)
                except BlockingIOError:
                    pass
        i = self.buf.index(pat) + len(pat); out, self.buf = self.buf[:i], self.buf[i:]
        return out.decode("latin1")


def read_lcd():
    r = subprocess.run(["bash", DSREAD, hex(LCDM), "16"], capture_output=True, text=True)
    words = [int(x, 16) for x in r.stdout.split()]
    assert len(words) == 16, "LCD read failed: " + r.stderr[-200:]
    return words


def mode_run(image, script, ref, prefix):
    cmds = commands(script)
    play, tail = cmds[:-2], cmds[-2:]
    snap_at = {60, 200, len(play)}                      # LCD read-backs while the game waits after these many commands
    con = Console()
    t0 = time.monotonic()
    r = subprocess.run(["bash", DSFLASH, image], capture_output=True, text=True)
    t_flash = time.monotonic() - t0
    assert r.returncode == 0, "flash failed: " + r.stdout + r.stderr
    text_all = ""
    first_text, rec = con.read_record(timeout=30)       # opening text and the first status record
    text_all += first_text
    rows = []; lcd_log = []

    def parse(rec):
        f = rec.split("|", 6)
        return dict(score=int(f[0]), moves=int(f[1]), total_us=int(f[2]), compute_us=int(f[3]), ins=int(f[4]), stack_free=int(f[5]), status=f[6])
    start = parse(rec)
    last = start
    for n, c in enumerate(play, 1):
        t = time.monotonic()
        con.send(c)
        text, rec = con.read_record()
        rt = time.monotonic() - t
        text_all += text
        last = parse(rec); last.update(n=n, cmd=c, host_ms=rt * 1000)
        rows.append(last)
        if n in snap_at:
            words = read_lcd()
            shown = decode_lcd(words)
            lcd_log.append((n, last["score"], last["moves"], shown, last["status"], ["%08x" % w for w in words[:16]]))
    # the game now waits for the next command (quit): the last status record and the LCD read-back were taken above
    for c in tail:
        con.send(c)
    text_all += con.read_until(b"\x01Q|")
    text_all += con.read_until(b"\n")
    time.sleep(0.5)
    # let the board restart the game and settle (it sends B and S records again)
    text_all_rest = con.buf
    board = normalise(text_all)
    refT = normalise(open(ref, encoding="latin1").read())
    # the board's echo is the same as the interpreter's; the board's text after the last command ends at the Q record
    bl, rl = board.splitlines(), refT.splitlines()
    diff = [d for d in difflib.unified_diff(rl, bl, "mac", "board", lineterm="", n=1)]
    ndiff = sum(1 for d in diff if d[:1] in "+-" and d[:3] not in ("+++", "---"))
    open(prefix + "-transcript.txt", "w", encoding="latin1").write(board)
    open(prefix + "-diff.txt", "w").write("\n".join(diff) + "\n")
    with open(prefix + "-records.csv", "w", newline="") as f:
        w = csv.writer(f); w.writerow(["n", "command", "score", "moves", "host_ms", "total_us", "compute_us", "instructions", "stack_free", "status"])
        for r_ in rows:
            w.writerow([r_["n"], r_["cmd"], r_["score"], r_["moves"], round(r_["host_ms"], 1), r_["total_us"], r_["compute_us"], r_["ins"], r_["stack_free"], r_["status"]])
    ins_total = start["ins"] + sum(r_["ins"] for r_ in rows)
    comp = sum(r_["compute_us"] for r_ in rows) + start["compute_us"]
    tot = [r_["total_us"] / 1000 for r_ in rows]; hostm = [r_["host_ms"] for r_ in rows]
    worst = max(rows, key=lambda r_: r_["total_us"])
    ok_lcd = all(("%3d%3d" % (s, m)) == shown for (_, s, m, shown, _, _) in [(a[0], a[1], a[2], a[3], a[4], a[5]) for a in lcd_log])
    final = lcd_log[-1]
    ref_ins = int(open(os.path.join(os.path.dirname(ref), os.path.basename(ref).replace(".txt", "") + "-instructions.txt")).read())
    out = []
    P = out.append
    P("flash_s=%.1f" % t_flash)
    P("commands=%d (script lines %d, of them quit and y after the LCD read)" % (len(play), len(cmds)))
    P("startup_ms total=%.1f compute=%.1f (first status record: opening text and story load)" % (start["total_us"] / 1000, start["compute_us"] / 1000))
    P("transcript_lines board=%d mac=%d differing_lines=%d" % (len(bl), len(rl), ndiff))
    P("instructions board=%d mac=%d equal=%s" % (ins_total - 0, ref_ins, ins_total == ref_ins))
    P("response_ms_board_total mean=%.1f median=%.1f max=%.1f (command %d %r)" % (statistics.mean(tot), statistics.median(tot), max(tot), worst["n"], worst["cmd"]))
    P("response_ms_compute_only mean=%.1f max=%.1f" % (statistics.mean(r_["compute_us"] for r_ in rows) / 1000, max(r_["compute_us"] for r_ in rows) / 1000))
    P("response_ms_host_roundtrip mean=%.1f max=%.1f" % (statistics.mean(hostm), max(hostm)))
    P("instructions_per_second=%d (all instructions / all compute time, UART transmit loop excluded)" % round(ins_total / (comp / 1e6)))
    P("stack_free_min_bytes=%d of %s" % (min(r_["stack_free"] for r_ in rows), "3072"))
    for n, s, m, shown, status, words in lcd_log:
        P("LCD after command %d: UART status %r -> record score=%d moves=%d; LCD memory decodes to %r; match=%s; LCDM words %s" %
          (n, status.strip(), s, m, shown, ("%3d%3d" % (s, m)) == shown, " ".join(words[:4]) + " ..."))
    fscore = re.search(r"Score:\s*(\d+)\s+Moves:\s*(\d+)", final[4])
    P("final status line: score=%s moves=%s; LCD=%r; match=%s" % (fscore.group(1), fscore.group(2), final[3], ("%3d%3d" % (int(fscore.group(1)), int(fscore.group(2)))) == final[3]))
    P("PASS=%s" % (ndiff == 0 and ok_lcd and ins_total == ref_ins))
    open(prefix + "-summary.txt", "w").write("\n".join(out) + "\n")
    print("\n".join(out))
    return 0 if (ndiff == 0 and ok_lcd) else 1


if __name__ == "__main__":
    m = sys.argv[1]
    if m == "ref":
        mode_ref(*sys.argv[2:6])
    elif m == "run":
        sys.exit(mode_run(*sys.argv[2:6]))
    else:
        print(__doc__); sys.exit(2)
