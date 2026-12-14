#!/usr/bin/env python3
"""Drive NuttX on the LP-AM243 over its serial port and check what it prints.

  nuttx_host.py run <image> <log> [--port <console>] [--ostest-secs 900]
      load the image (RAM only), wait for the prompt, run the shell checks, then upstream's ostest; write the log;
      the last line is "RESULT <passed> of <total>" for the shell checks, and "OSTEST ..." lines give ostest's own result.

Checks are lines starting PASS or FAIL. The image is loaded with am243x/tools/ram_run.js, which resets only the core."""
import argparse, os, re, subprocess, sys, time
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
PROMPT = b"nsh> "


class Console:
    def __init__(self, port, log):
        self.p = port; self.log = log; self.buf = b""
    def say(self, s):
        self.log.write(s + "\n"); self.log.flush(); print(s, flush=True)
    def until(self, token, timeout):
        """read until `token` (bytes) appears in the buffer; return (text up to and including it, seconds it took)"""
        t0 = time.monotonic(); end = t0 + timeout
        while time.monotonic() < end:
            i = self.buf.find(token)
            if i >= 0:
                out = self.buf[:i + len(token)]; self.buf = self.buf[i + len(token):]
                return out.decode("latin-1"), time.monotonic() - t0
            self.buf += self.p.read(512)
        out = self.buf.decode("latin-1"); self.buf = b""
        return out + "\n<TIMEOUT>", time.monotonic() - t0
    def cmd(self, line, timeout=20, token=PROMPT):
        self.buf = b""; self.p.reset_input_buffer()
        t0 = time.monotonic()
        self.p.write((line + "\r").encode()); self.p.flush()
        out, _ = self.until(token, timeout)
        dt = time.monotonic() - t0
        for l in out.replace("\r", "").split("\n"):
            self.log.write("  < " + l + "\n")
        return out.replace("\r", ""), dt


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode"); ap.add_argument("image"); ap.add_argument("logfile")
    ap.add_argument("--port", default=None); ap.add_argument("--ostest-secs", type=float, default=900)
    a = ap.parse_args(); a.port = a.port or default_port()
    results = []
    def check(name, ok, detail=""):
        results.append(ok); c.say(("PASS " if ok else "FAIL ") + name + (" : " + detail if detail else ""))
    with open(a.logfile, "w") as log, serial.Serial(a.port, 115200, timeout=0.2) as port:
        c = Console(port, log)
        time.sleep(0.5); port.reset_input_buffer()
        t_load0 = time.monotonic()
        r = subprocess.run([RUN or find_ccs_run(), RAM_RUN, a.image], capture_output=True, text=True, timeout=240)
        t_loaded = time.monotonic()
        if "FRL_RUN" not in r.stdout:
            sys.exit("load failed:\n" + r.stdout[-800:] + r.stderr[-800:])
        boot, dt = c.until(PROMPT, 15)
        c.say("BOOT load_returned_to_prompt_s=%.2f" % (time.monotonic() - t_loaded))
        for l in boot.replace("\r", "").split("\n"):
            log.write("  < " + l + "\n")
        check("banner", "NuttShell (NSH) NuttX-" in boot, boot.strip().splitlines()[0] if boot.strip() else "none")
        check("prompt", boot.endswith("nsh> "))
        out, _ = c.cmd("help"); check("help lists commands", all(w in out for w in ("echo", "free", "ps", "uname", "sleep", "ostest")))
        out, _ = c.cmd("uname -a"); check("uname -a", re.search(r"NuttX 13\.1\.1 \S+ .* arm lp-am243", out) is not None, out.split("\n")[1] if "\n" in out else out)
        out, _ = c.cmd("echo frl-am243-ok"); check("echo", "\nfrl-am243-ok\n" in out)
        out, _ = c.cmd("free")
        m = re.search(r"^\s*(\d+)\s+(\d+)\s+(\d+)\s+(\d+)\s+(\d+)\s+\d+\s+\d+\s+Umem", out, re.M)
        check("free: heap total 1.10 to 1.20 MB (1.31 MB of OCSRAM less the 0.23 MB image)", m is not None and 1_100_000 < int(m.group(1)) < 1_200_000, m.group(0) if m else out)
        out, _ = c.cmd("ps")
        check("ps: idle and nsh tasks", "Idle_Task" in out and "nsh_main" in out and "Task" in out, "")
        out, _ = c.cmd("cat /proc/uptime"); up0 = float(out.split("\n")[1].split()[0]) if re.search(r"\d", out) else -1
        t0 = time.monotonic(); out, dt = c.cmd("sleep 5", 20); dt_s = dt
        check("sleep 5 on the Mac clock within 0.2 s", abs(dt_s - 5.0) < 0.2, "%.3f s" % dt_s)
        out, _ = c.cmd("cat /proc/uptime"); up1 = float(out.split("\n")[1].split()[0]) if re.search(r"\d", out) else -1
        # a long gap measured both ways: the board's uptime against the Mac's clock
        t_a = time.monotonic(); o, _ = c.cmd("cat /proc/uptime"); ua = float(o.split("\n")[1].split()[0])
        time.sleep(30)
        t_b = time.monotonic(); o, _ = c.cmd("cat /proc/uptime"); ub = float(o.split("\n")[1].split()[0])
        ratio = (ub - ua) / (t_b - t_a)
        check("tick rate against the Mac clock within 0.1 percent over 30 s", abs(ratio - 1) < 0.001, "board %.3f s, Mac %.3f s, ratio %.5f" % (ub - ua, t_b - t_a, ratio))
        out, _ = c.cmd("frlswitch", 60)
        ys = re.search(r"FRLSWITCH yield median_cycles_per_switch=([\d.]+) min=([\d.]+) max=([\d.]+)", out)
        ss = re.search(r"FRLSWITCH semaphore median_cycles_per_switch=([\d.]+) min=([\d.]+) max=([\d.]+)", out)
        check("frlswitch: yield switch time printed, 100 batches", ys is not None, ys.group(0) if ys else out[-200:])
        check("frlswitch: semaphore switch time printed, 100 batches", ss is not None, ss.group(0) if ss else out[-200:])
        c.say("SHELL RESULT %d of %d" % (sum(results), len(results)))
        # ostest
        t0 = time.monotonic()
        out, dt = c.cmd("ostest", a.ostest_secs, token=b"ostest_main: Exiting with status")
        tail, _ = c.until(PROMPT, 10)
        text = out + tail
        c.say("OSTEST wall_s=%.1f" % (time.monotonic() - t0))
        m = re.search(r"ostest_main: Exiting with status (-?\d+)", text)
        check("ostest exits with status 0", m is not None and m.group(1) == "0", m.group(0) if m else "no exit line (timeout or hang)")
        user_end = "user_main: Exiting" in text
        check("ostest ran to the end of user_main", user_end)
        # per-test tally: every 'xxx: ...' section header that upstream prints; failures are lines with ERROR, FAIL, assert or abort
        errs = [l for l in text.split("\n") if re.search(r"ERROR|FAIL|fail|assert|abort|PANIC|panic", l) and "ostest_main: Exiting" not in l]
        c.say("OSTEST error_lines=%d" % len(errs))
        for l in errs[:40]: c.say("OSTEST ERRLINE " + l.strip())
        t = text.replace("\r", "")
        heads = re.findall(r"^user_main: (.* tests?)$", t, re.M)
        tables = re.findall(r"(?:End of test|Final) memory usage:\n.*\n=+.*\narena +(\w+) +(\w+)\n.*\n.*\nuordblks +(\w+) +(\w+)", t)
        c.say("OSTEST sections_run=%d memory_tables=%d" % (len(heads), len(tables)))
        c.say("OSTEST sections: " + "; ".join(heads))
        check("ostest ran 30 test sections, each closed by a memory table", len(heads) == 30 and len(tables) >= 30, "%d sections, %d tables" % (len(heads), len(tables)))
        grew = [(int(a, 16), int(b, 16)) for _, _, a, b in tables if int(b, 16) > int(a, 16)]
        c.say("OSTEST memory_tables_where_used_heap_grew=%d (bytes: %s)" % (len(grew), ", ".join("+%d" % (b - a) for a, b in grew)))
        c.say("OSTEST arena_changed=%d" % sum(1 for x, y, _, _ in tables if x != y))
        c.say("RESULT %d of %d" % (sum(results), len(results)))
        c.say("OSTEST_TEXT_BEGIN"); log.write(text + "\nOSTEST_TEXT_END\n")

if __name__ == "__main__":
    main()
