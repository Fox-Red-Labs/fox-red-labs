#!/usr/bin/env python3
"""Drive RunCPM on the LP-AM243 over its serial port and check it.

  runcpm_host.py run <image.out> <log> [--zex doc|all|none] [--groups N] [--port <console>] [--no-load]

Loads the image into RAM (am243x/tools/ram_run.js, flash untouched) with the console already open, then types at the CP/M prompt, one
character at a time, waiting for each echo (the UART has a 64-byte receive FIFO and no flow control). Checks, each counted:
  boot      banner, the emulated-clock estimate upstream prints, the first A0> prompt
  disk      DIR lists every file the image put on the disk; TYPE of a known file returns its exact bytes
  write     PUTF (console input to a file), TYPE of that file returns the same bytes; PATN writes 8 kB of pattern and reads it back
  warm      a program exit and a ^C at the prompt both warm-boot; the files and the pattern are still there after each
  zex       the Z80 instruction exerciser: every group line must end in OK, and the run must end with "Tests complete"
The board's own millisecond clock (cycle counter, read through UPTIME.COM) times the exerciser; the Mac's clock times the same interval."""
import os, re, subprocess, sys, time
import serial

HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
def find_ccs_run():
    """CCStudio's scripting run.sh: FRL_CCS (the ccs folder) first, then the usual TI install folders."""
    import glob
    ccs = os.environ.get("FRL_CCS", "")
    if ccs:
        for c in (os.path.join(ccs, "scripting", "run.sh"), os.path.join(ccs, "ccs", "scripting", "run.sh"), ccs):
            if os.path.isfile(c) and c.endswith("run.sh"): return c
    roots = ["/Applications/ti", os.path.expanduser("~/ti")] + ([os.environ["FRL_TI_ROOT"]] if os.environ.get("FRL_TI_ROOT") else [])
    for r in roots:
        hits = sorted(glob.glob(os.path.join(r, "ccs*", "ccs", "scripting", "run.sh")))
        if hits: return hits[-1]
    sys.exit("CCStudio scripting/run.sh not found: install CCStudio or set FRL_CCS to its ccs folder")
def default_port():
    """The probe's second serial port: FRL_PORT, else the only /dev/cu.usbmodem*1 present, else stop with a message."""
    import glob
    p = os.environ.get("FRL_PORT")
    if p: return p
    hits = sorted(glob.glob("/dev/cu.usbmodem*1"))
    if len(hits) == 1: return hits[0]
    sys.exit("set FRL_PORT or pass --port: %s" % ("several probes found: " + ", ".join(hits) if hits else "no /dev/cu.usbmodem*1 console found"))
RUN = None; RAM_RUN = os.path.join(REPO, "am243x", "tools", "ram_run.js")
PROMPT = b"A0>"
FILES = ["HELLO.TXT", "UPTIME.COM", "PUTF.COM", "PATN.COM", "ZEXDOC.COM", "ZEXALL.COM"]
HELLO = b"Hello from the RAM disk.\r\nSecond line.\r\n"
TEXT_LINES = ["alpha 123", "Bravo; 456 !", "the quick brown fox 0123456789"]
TEXT = b"".join(l.encode() + b"\r\n" for l in TEXT_LINES)


class Con:
    def __init__(self, port, log):
        self.p = port; self.log = log; self.buf = b""; self.t0 = time.time()

    def pump(self, dur=0.2):
        d = self.p.read(4096)
        if d:
            self.buf += d; self.log.write(d.decode("latin-1").replace("\r", "")); self.log.flush()
        return d

    def wait(self, pat, timeout):
        """Read until pat (bytes) is in the unread buffer; return the text up to and including it, or None."""
        end = time.time() + timeout
        while time.time() < end:
            i = self.buf.find(pat)
            if i >= 0:
                out = self.buf[: i + len(pat)]; self.buf = self.buf[i + len(pat):]; return out
            self.pump()
        return None

    def drain(self, quiet=0.4):
        end = time.time() + quiet
        while time.time() < end:
            if self.pump(): end = time.time() + quiet
        out = self.buf; self.buf = b""; return out

    def send_line(self, text, echo_timeout=5):
        """Type text and Enter, a character at a time, each waiting for its echo. Returns True if every echo came back."""
        ok = True
        for ch in text + "\r":
            self.p.write(ch.encode()); self.p.flush()
            want = b"\n" if ch == "\r" else ch.encode()
            end = time.time() + echo_timeout; got = False
            while time.time() < end and not got:
                self.pump()
                i = self.buf.find(want)
                if i >= 0:
                    self.buf = self.buf[i + 1:]; got = True
            ok = ok and got
        return ok

    def command(self, text, timeout=20):
        """Type a command at the prompt; return (echo_ok, output text up to the next A0> prompt or None)."""
        self.log.write("\n> %s\n" % text)
        ok = self.send_line(text)
        out = self.wait(PROMPT, timeout)
        return ok, (out.replace(b"\r", b"") if out is not None else None)


def parse_up(text):
    m = re.search(rb"UP=([0-9A-F]{8})", text or b"")
    return int(m.group(1), 16) if m else None


def main():
    if sys.argv[1] != "run": sys.exit(__doc__)
    image, logpath = os.path.abspath(sys.argv[2]), sys.argv[3]
    arg = lambda k, d=None: sys.argv[sys.argv.index(k) + 1] if k in sys.argv else d
    zex = arg("--zex", "doc"); groups = int(arg("--groups", "67")); portname = arg("--port") or default_port()
    checks = []; info = {}

    def check(name, ok, note=""):
        checks.append((name, bool(ok), note)); log.write("%s %s%s\n" % ("PASS" if ok else "FAIL", name, ("  " + note) if note else "")); log.flush()

    with serial.Serial(portname, 115200, timeout=0.2) as port, open(logpath, "w") as log:
        con = Con(port, log)
        time.sleep(0.5); port.reset_input_buffer()
        log.write("# RunCPM on the LP-AM243: host script run, %s\n" % time.strftime("%Y-%m-%d %H:%M:%S"))
        if "--no-load" not in sys.argv:
            load = subprocess.run([RUN or find_ccs_run(), RAM_RUN, image], capture_output=True, text=True, timeout=240)
            if "FRL_RUN" not in load.stdout: sys.exit("load failed:\n" + load.stdout[-800:] + load.stderr[-800:])
        t_load = time.time()
        # ---- boot
        out = con.wait(PROMPT, 90)
        t_prompt = time.time() - t_load
        check("boot: first A0> prompt", out is not None, "%.1f s after the load command returned" % t_prompt)
        txt = (out or b"").decode("latin-1").replace("\r", "")
        check("boot: RUNCPM READY line", "RUNCPM READY" in txt)
        m = re.search(r"(\d+) T-states in (\d+) ms", txt); e = re.search(r"Estimated Z80 clock speed: (\d+) MHz", txt)
        check("boot: upstream's clock estimate printed", bool(m and e), "%s T-states in %s ms, %s MHz" % (m.group(1), m.group(2), e.group(1)) if m and e else "")
        if m: info["est_tstates"] = int(m.group(1)); info["est_ms"] = int(m.group(2))
        check("boot: internal CCP and CPU model named", "CCP-INTERNAL" in txt and "Model 1" in txt, "")
        pm = re.search(rb"PROMPT_MS=(\d+)", con.drain(0.6))
        check("boot: board reports the time it reached the prompt", bool(pm), "%s ms from the cycle counter's reset (disk fill and clock estimate included)" % (pm.group(1).decode() if pm else "?"))
        if pm: info["prompt_ms"] = int(pm.group(1))
        # ---- disk
        ok, dirtxt = con.command("DIR")
        check("disk: DIR answered", ok and dirtxt is not None)
        names = set(re.findall(r"(\S+)\s+(\w+)\s*(?:\||$)", (dirtxt or b"").decode("latin-1"), re.M))
        listed = {"%s.%s" % (a, b) for a, b in names}
        for f in FILES: check("disk: DIR lists " + f, f in listed)
        ok, tx = con.command("TYPE HELLO.TXT")
        check("disk: TYPE HELLO.TXT returns the exact bytes", tx is not None and HELLO.replace(b"\r", b"") in tx, repr(tx)[:80])
        ok, up = con.command("UPTIME"); up0 = parse_up(up)
        check("clock: UPTIME prints the board's millisecond count", up0 is not None, "UP=%s ms" % up0)
        info["up_first"] = up0
        # ---- write from CP/M and read back
        log.write("\n> PUTF T.TXT\n")
        ok = con.send_line("PUTF T.TXT")
        for l in TEXT_LINES: ok = con.send_line(l) and ok
        ok = con.send_line("") and ok
        out = con.wait(PROMPT, 20)
        check("write: PUTF takes console lines and reports OK", ok and out is not None and b"PUTF OK" in out)
        ok, tx = con.command("TYPE T.TXT")
        check("write: TYPE T.TXT returns the same bytes that were typed", tx is not None and TEXT.replace(b"\r", b"") in tx, repr(tx)[:120])
        ok, tx = con.command("PATN")
        check("write: PATN writes 64 records and reads them back", tx is not None and b"PATN OK 64" in tx, repr(tx)[:80])
        ok, tx = con.command("DIR")
        listed2 = {"%s.%s" % (a, b) for a, b in re.findall(r"(\S+)\s+(\w+)\s*(?:\||$)", (tx or b"").decode("latin-1"), re.M)}
        check("write: DIR lists T.TXT and PATN.DAT", {"T.TXT", "PATN.DAT"} <= listed2, ", ".join(sorted(listed2)))
        # ---- warm boot: the program exits above already warm-booted; now ^C at the prompt, as a user would
        log.write("\n> ^C\n")
        port.write(b"\x03"); port.flush()
        out = con.wait(PROMPT, 10)
        check("warm: ^C at the prompt warm-boots to A0>", out is not None and b"RunCPM Version" in out)
        ok, tx = con.command("TYPE T.TXT")
        check("warm: T.TXT unchanged after the warm boot", tx is not None and TEXT.replace(b"\r", b"") in tx)
        ok, tx = con.command("PATN V")
        check("warm: PATN.DAT verifies byte for byte after the warm boot", tx is not None and b"PATN VERIFY OK 64" in tx, repr(tx)[:80])
        # ---- the Z80 instruction exerciser
        if zex != "none":
            prog = "ZEXDOC" if zex == "doc" else "ZEXALL"
            ok, upa = con.command("UPTIME"); a = parse_up(upa)
            log.write("\n> %s\n" % prog)
            t0 = time.time(); ok = con.send_line(prog); lines = []
            seen = 0; end = time.time() + 3600; done = False; t_s = t_e = None
            while time.time() < end and not done:
                con.pump()
                while b"\n" in con.buf:
                    line, con.buf = con.buf.split(b"\n", 1)
                    s = line.decode("latin-1").replace("\r", "").strip()
                    if "...." in s or s.endswith("OK") or "ERROR" in s: lines.append((time.time() - t0, s))
                    if "Z80 instruction exerciser" in s: t_s = time.time()
                    if "Tests complete" in s: done = True; t_e = time.time()
                    if done: break
            wall = time.time() - t0
            ok_n = sum(1 for _, s in lines if s.endswith("OK")); bad = [s for _, s in lines if "ERROR" in s]
            for i, (t, s) in enumerate(lines): log.write("# group %2d at %7.1f s: %s\n" % (i + 1, t, s))
            check("zex: %s ended with 'Tests complete'" % prog, done)
            check("zex: %d group lines, expected %d" % (len(lines), groups), len(lines) == groups)
            for _, s in lines: check("zex: " + s, s.endswith("OK"))
            check("zex: no ERROR line", not bad, "; ".join(bad)[:200])
            out = con.wait(PROMPT, 20)
            em = re.search(rb"EXERCISER_MS=(\d+)", con.drain(0.6))
            check("clock: board reports the exerciser's run time", bool(em), "%s ms" % (em.group(1).decode() if em else "?"))
            if em and t_s and t_e:
                board_ms = int(em.group(1)); mac_s = t_e - t_s
                info.update(zex_prog=prog, zex_board_ms=board_ms, zex_mac_s=round(mac_s, 3))
                log.write("# exerciser time: board %d ms (cycle counter, first line to last line), Mac %.3f s (same two lines as they arrived), difference %+.3f%%\n" % (board_ms, mac_s, (board_ms / 1000.0 - mac_s) / mac_s * 100))
                check("clock: board and Mac agree on the exerciser's time within 0.1%", abs(board_ms / 1000.0 - mac_s) / mac_s < 0.001, "board %.3f s, Mac %.3f s" % (board_ms / 1000.0, mac_s))
                T = 46734978649
                log.write("# emulated speed: %.2f MHz-equivalent (46,734,978,649 T-states / %.3f s), %.2f times a 4 MHz Z80\n" % (T / (board_ms / 1000.0) / 1e6, board_ms / 1000.0, T / (board_ms / 1000.0) / 4e6))
        passed = sum(1 for c in checks if c[1])
        log.write("\nRESULT %d of %d checks pass\n" % (passed, len(checks)))
        log.write("INFO %r\n" % info)
    print("%d of %d" % (passed, len(checks)))
    return 0 if passed == len(checks) else 1


sys.exit(main())
