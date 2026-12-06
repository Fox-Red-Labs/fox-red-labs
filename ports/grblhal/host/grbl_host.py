#!/usr/bin/env python3
"""Drive grblHAL on the LP-AM13E230 over its serial port and check it.

  grbl_host.py --port /dev/cu.usbmodem<serial>1 [--log run1.txt] [--rates 50,100,...]

Nothing is wired to the board. The firmware reads each step and direction pin back through the GPIO input path
in the step-pulse-off interrupt and keeps the counts; `$STEPS` prints them and `$STEPS=0` clears them. Every
move below is checked against steps-per-mm times the commanded distance, per axis and per direction, and
against the `?` position. Needs pyserial. Python 3.8 or newer.

Exit status 0 when every check passes. Last line: `RESULT passed=<n> failed=<m>`.
"""
import argparse
import math
import random
import re
import sys
import time

import serial

SPM = {"X": 100.0, "Y": 200.0, "Z": 400.0}      # steps per mm written to $100, $101, $102 at the start of each run
AX = "XYZ"

passed = 0
failed = 0
logf = None


def log(msg=""):
    print(msg)
    if logf:
        logf.write(msg + "\n")
        logf.flush()


def check(name, ok, detail=""):
    global passed, failed
    if ok:
        passed += 1
        log("PASS  %s%s" % (name, ("  " + detail) if detail else ""))
    else:
        failed += 1
        log("FAIL  %s%s" % (name, ("  " + detail) if detail else ""))
    return ok


class Board:
    def __init__(self, port):
        self.s = serial.Serial(port, 115200, timeout=0.05)
        self.buf = b""

    def drain(self, quiet=0.15):
        end = time.time() + quiet
        out = b""
        while time.time() < end:
            d = self.s.read(512)
            if d:
                out += d
                end = time.time() + quiet
        return out.decode("latin1")

    def line(self, text, timeout=10.0):
        """Send one line and collect everything up to the 'ok' or 'error:n' that ends it."""
        self.s.write(text.encode() + b"\n")
        return self.collect(timeout)

    def collect(self, timeout=10.0):
        end = time.time() + timeout
        txt = ""
        while time.time() < end:
            d = self.s.read(512)
            if d:
                txt += d.decode("latin1")
                if re.search(r"(^|\n)(ok|error:\d+)\r?\n", txt):
                    return txt
        return txt

    def status(self):
        self.s.write(b"?")
        end = time.time() + 2.0
        txt = ""
        while time.time() < end:
            d = self.s.read(256)
            if d:
                txt += d.decode("latin1")
                m = re.search(r"<[^>]*>", txt)
                if m:
                    return m.group(0)
        return ""

    def wait_idle(self, timeout=60.0):
        end = time.time() + timeout
        st = ""
        while time.time() < end:
            st = self.status()
            if st.startswith("<Idle"):
                return st
            time.sleep(0.05)
        return st

    def reset(self):
        """Soft reset (Ctrl-X). Returns (welcome text, seconds from the byte to the welcome line)."""
        self.s.reset_input_buffer()
        t0 = time.time()
        self.s.write(b"\x18")
        txt = ""
        while time.time() - t0 < 5.0:
            d = self.s.read(256)
            if d:
                txt += d.decode("latin1")
                if "help]" in txt:
                    break
        t = time.time() - t0
        self.drain(0.2)
        return txt, t

    def counts(self):
        txt = self.line("$STEPS")
        m = re.search(r"\[STEPS:([^\]]*)\]", txt)
        if not m:
            return None
        d = {}
        for kv in m.group(1).split(";"):
            if "=" in kv:
                k, v = kv.split("=")
                d[k] = [int(x) for x in v.split(",")]
        return d

    def clear(self):
        self.line("$STEPS=0")

    def zero(self):
        return self.line("$STEPS=Z")


def pp(st):
    m = re.search(r"PP:(-?\d+),(-?\d+),(-?\d+)", st)
    return [int(x) for x in m.groups()] if m else None


def mpos(st):
    m = re.search(r"MPos:([-\d.]+),([-\d.]+),([-\d.]+)", st)
    return [float(x) for x in m.groups()] if m else None


POS = [0, 0, 0]        # absolute machine position in steps, kept in step with what the moves should have done


def run_move(b, name, lines, expect_net, expect_total=None, tol_pos=0.0006, track=True):
    """Clear the counters, send the G-code lines, wait for Idle, then check counts and position.

    expect_net: net steps per axis (forward minus reverse). expect_total: steps per axis in each direction as
    ([fwd], [rev]) when the path is a straight line or a table of exact moves; None for arcs.
    """
    b.clear()
    ok_lines = True
    for ln in lines:
        r = b.line(ln, timeout=30.0)
        if "error" in r:
            ok_lines = False
            log("      %s -> %s" % (ln, r.strip().replace("\r\n", " | ")))
    st = b.wait_idle()
    c = b.counts()
    if c is None:
        return check(name, False, "no $STEPS reply")
    net_pad = [c["pad_fwd"][i] - c["pad_rev"][i] for i in range(3)]
    net_iss = [c["iss_fwd"][i] - c["iss_rev"][i] for i in range(3)]
    pos = mpos(st)
    ok = ok_lines and st.startswith("<Idle")
    ok = ok and net_pad == list(expect_net)
    ok = ok and c["pad_fwd"] == c["iss_fwd"] and c["pad_rev"] == c["iss_rev"] and c["merged"][0] == 0
    want_abs = [POS[i] + expect_net[i] for i in range(3)]
    ok = ok and (c["core"] == want_abs or not track)
    if expect_total is not None:
        ok = ok and c["pad_fwd"] == expect_total[0] and c["pad_rev"] == expect_total[1]
    if pos is not None:
        want = [want_abs[i] / SPM[AX[i]] for i in range(3)]
        ok = ok and (all(abs(pos[i] - want[i]) <= tol_pos for i in range(3)) or not track)
    detail = "net %s expected %s, fwd %s rev %s, MPos %s" % (net_pad, list(expect_net), c["pad_fwd"], c["pad_rev"], pos)
    if track:
        POS[:] = want_abs
    return check(name, ok, detail)


def settings(b):
    txt = b.line("$$", timeout=5.0)
    d = {}
    for m in re.finditer(r"\$(\d+)=([^\r\n]*)", txt):
        d[int(m.group(1))] = m.group(2)
    return d


def run(args):
    b = Board(args.port)
    b.drain(0.3)

    # ---- welcome and build info ----
    txt, t = b.reset()
    check("welcome line starts with Grbl", re.search(r"\bGrbl\w* ", txt) is not None, repr(txt.strip()[:60]) + "  %.0f ms after Ctrl-X" % (t * 1000))
    info = b.line("$I", timeout=3.0)
    check("$I names grblHAL, the driver and the board", all(k in info for k in ("[VER:", "[FIRMWARE:grblHAL]", "[DRIVER:AM13E230]", "[BOARD:LP-AM13E230]")),
          " ".join(re.findall(r"\[(?:VER|DRIVER|BOARD)[^\]]*\]", info)))

    # ---- settings read and write ----
    d0 = settings(b)
    check("$$ lists the settings", len(d0) >= 40 and 100 in d0 and 0 in d0, "%d settings" % len(d0))
    r = b.line("$100=%g" % SPM["X"])
    r = b.line("$101=%g" % SPM["Y"])
    r = b.line("$102=%g" % SPM["Z"])
    b.line("$110=3000"); b.line("$111=3000"); b.line("$112=3000")
    b.line("$120=500"); b.line("$121=500"); b.line("$122=500")
    b.line("$130=400"); b.line("$131=400"); b.line("$132=400")
    d1 = settings(b)
    got = [float(d1.get(100, "0")), float(d1.get(101, "0")), float(d1.get(102, "0"))]
    check("$100 $101 $102 write and read back", got == [SPM["X"], SPM["Y"], SPM["Z"]], str(got))
    r = b.line("$0=7")
    check("$0=7 accepted", "ok" in r and float(settings(b).get(0, "0")) == 7.0, settings(b).get(0, "?"))
    r = b.line("$0=5")
    r = b.line("$100=-1")
    check("$100=-1 refused with error:", "error:" in r, r.strip().replace("\r\n", " "))
    check("setting kept after the refused write", float(settings(b)[100]) == SPM["X"])
    b.line("$X")

    b.line("G21"); b.line("G90"); b.line("G17"); b.line("G94")
    z = b.zero()
    check("$STEPS=Z zeroes the machine position", "ok" in z and (mpos(b.wait_idle()) or [1])[0] == 0.0, z.strip())

    # ---- single-axis moves, both directions (G0 and G1) ----
    b.line("G91")
    for ax_i, ax in enumerate(AX):
        spm = SPM[ax]
        for sign in (1, -1):
            dist = 12.5 * sign
            net = [0, 0, 0]
            net[ax_i] = int(round(dist * spm))
            tot_f = [0, 0, 0]; tot_r = [0, 0, 0]
            (tot_f if sign > 0 else tot_r)[ax_i] = abs(net[ax_i])
            run_move(b, "G0 %s%+g  (%d steps)" % (ax, dist, abs(net[ax_i])), ["G0 %s%g" % (ax, dist)], net, (tot_f, tot_r))
        dist = 7.25
        net = [0, 0, 0]; net[ax_i] = int(round(dist * spm))
        tot_f = [0, 0, 0]; tot_f[ax_i] = net[ax_i]
        run_move(b, "G1 %s%g F900" % (ax, dist), ["G1 %s%g F900" % (ax, dist)], net, (tot_f, [0, 0, 0]))
        net = [0, 0, 0]; net[ax_i] = -int(round(dist * spm))
        tot_r = [0, 0, 0]; tot_r[ax_i] = -net[ax_i]
        run_move(b, "G1 %s%g F900" % (ax, -dist), ["G1 %s%g F900" % (ax, -dist)], net, ([0, 0, 0], tot_r))

    # ---- diagonal in all three axes ----
    net = [int(round(10 * SPM["X"])), int(round(-6 * SPM["Y"])), int(round(4 * SPM["Z"]))]
    run_move(b, "G1 X10 Y-6 Z4 F1200 (3-axis diagonal)", ["G1 X10 Y-6 Z4 F1200"], net,
             ([net[0], 0, net[2]], [0, -net[1], 0]))
    run_move(b, "G1 X-10 Y6 Z-4 F1200 (back)", ["G1 X-10 Y6 Z-4 F1200"], [-n for n in net],
             ([0, -net[1], 0], [net[0], 0, net[2]]))

    # ---- arc: half circle in XY, clockwise, 10 mm radius ----
    net = [int(round(20 * SPM["X"])), 0, 0]
    run_move(b, "G2 X20 Y0 I10 J0 F1500 (half circle)", ["G2 X20 Y0 I10 J0 F1500"], net, None)
    # the segments of an arc each end on a rounded step position, so the totals per direction are not simply the chord:
    net = [-int(round(20 * SPM["X"])), 0, 0]
    run_move(b, "G3 X-20 Y0 I-10 J0 F1500 (half circle back)", ["G3 X-20 Y0 I-10 J0 F1500"], net, None)

    # ---- 200-line program ----
    rnd = random.Random(20261204)
    pos = [0, 0, 0]
    lines = ["G1 F1800"]
    tot_f = [0, 0, 0]; tot_r = [0, 0, 0]
    for i in range(199):
        step_mm = [rnd.randint(-8, 8) * 0.1 for _ in range(3)]      # multiples of 0.1 mm: whole steps at 100, 200 and 400 steps/mm
        new = [pos[k] + int(round(step_mm[k] * 10)) for k in range(3)]   # in tenths of a millimetre
        for k in range(3):
            ds = int(round(new[k] * SPM[AX[k]] / 10.0)) - int(round(pos[k] * SPM[AX[k]] / 10.0))
            if ds > 0: tot_f[k] += ds
            else: tot_r[k] += -ds
        pos = new
        lines.append("G1 X%.1f Y%.1f Z%.1f" % (pos[0] / 10.0, pos[1] / 10.0, pos[2] / 10.0))
    lines.append("G1 X0 Y0 Z0")
    for k in range(3):
        d_ = -pos[k] * SPM[AX[k]] / 10.0
        d_ = int(round(d_))
        if d_ > 0: tot_f[k] += d_
        else: tot_r[k] += -d_
    run_move(b, "200-line program (%d G1 lines, absolute, ends at zero)" % (len(lines) - 1), ["G90"] + lines, [0, 0, 0], (tot_f, tot_r))
    b.line("G91")

    # ---- feed hold and resume ----
    b.clear()
    b.line("G1 X40 F900")
    time.sleep(0.8)
    b.s.write(b"!")
    held = ""
    end = time.time() + 6.0
    while time.time() < end:
        held = b.status()
        if "Hold:0" in held:
            break
        time.sleep(0.05)
    check("feed hold reaches Hold:0", "Hold:0" in held, held[:40])
    pp1 = pp(b.status())
    time.sleep(0.6)
    pp2 = pp(b.status())
    check("no steps while held", pp1 is not None and pp1 == pp2, "PP %s then %s" % (pp1, pp2))
    part = pp2[0] if pp2 else 0
    check("part of the move done at the hold", 0 < part < int(40 * SPM["X"]), "%d of %d steps" % (part, int(40 * SPM["X"])))
    b.s.write(b"~")
    st = b.wait_idle()
    c = b.counts()
    check("resume finishes the move exactly", c is not None and c["pad_fwd"][0] == int(40 * SPM["X"]) and c["merged"][0] == 0 and st.startswith("<Idle"),
          "%s expected %d" % (c["pad_fwd"] if c else None, int(40 * SPM["X"])))
    b.line("G1 X-40 F2400"); b.wait_idle()

    # ---- soft reset in the middle of a move ----
    b.clear()
    b.line("G1 X40 F900")
    time.sleep(0.7)
    txt, t = b.reset()
    check("soft reset mid-move prints the welcome line again", "Grbl" in txt, "%.0f ms" % (t * 1000))
    c = b.counts()
    check("every step issued before the reset was seen at the pin", c is not None and c["pad_fwd"] == c["iss_fwd"] and 0 < c["pad_fwd"][0] < int(40 * SPM["X"]) and c["merged"][0] == 0,
          "pad %s issued %s" % (c["pad_fwd"] if c else None, c["iss_fwd"] if c else None))
    st = b.status()
    log("      state after the reset: %s" % st)
    b.line("$X")
    b.line("G21"); b.line("G91")
    b.clear()
    run_move(b, "move after the reset (G1 X5 F900)", ["G1 X5 F900"], [int(5 * SPM["X"]), 0, 0], ([int(5 * SPM["X"]), 0, 0], [0, 0, 0]),
             track=False)  # position origin is not known after an abort; counts are what is checked

    # ---- step timing: highest rate with no lost steps ----
    log("")
    log("step timing: X axis only, 1000 steps/mm, pulse 1 us")
    b.reset()
    b.line("$100=1000"); b.line("$0=1"); b.line("$110=6000000"); b.line("$120=100000"); b.line("$130=3000")
    b.line("G21"); b.line("G91"); b.line("G94"); b.zero()
    results = []
    best = 0
    for khz in args.rates:
        feed = khz * 1000.0 * 60.0 / 1000.0                  # mm/min at 1000 steps/mm
        steps = int(khz * 1000 * 1.2)                        # about 1.2 s of travel, so a long cruise
        dist = steps / 1000.0
        b.clear()
        t0 = time.time()
        b.line("G1 X%.3f F%.0f" % (dist, feed), timeout=120.0)
        st = b.wait_idle(timeout=60.0)
        el = time.time() - t0
        c = b.counts()
        if c is None:
            results.append((khz, False, None)); continue
        okc = c["pad_fwd"][0] == steps and c["iss_fwd"][0] == steps and c["core"][0] == steps and c["merged"][0] == 0 and st.startswith("<Idle")
        ach = steps / el / 1000.0                       # kHz over the whole move, host clock (ramps and the 50 ms poll included)
        okc = okc and ach >= 0.90 * khz
        cyc = 200e6
        results.append((khz, okc, c))
        log("  %6.0f kHz asked, %.0f kHz over the move: counted %d of %d  merged %d  pulse spacing min %.2f us  tick error %d..%d cycles  isr body min/mean/max %d/%d/%d cycles (%.2f us max)  pulse width mean %.2f us"
            % (khz, ach, c["pad_fwd"][0], steps, c["merged"][0], c["sp_min"][0] / cyc * 1e6, c["j_min"][0], c["j_max"][0],
               c["i_min"][0], c["i_mean"][0], c["i_max"][0], c["i_max"][0] / cyc * 1e6, c["w_mean"][0] / cyc * 1e6))
        if okc:
            best = max(best, khz)
        b.line("G1 X%.3f F%.0f" % (-dist, min(feed, 60000.0)), timeout=120.0); b.wait_idle(timeout=60.0)
    log("MAXRATE_KHZ %s" % best)
    check("a step rate of at least 50 kHz runs with every step counted", best >= 50, "highest tried that passed: %g kHz" % best)
    for khz, okc, c in results:
        if c is not None and khz == best:
            log("JITTER_CYCLES min %d max %d abs_mean %d  (200 MHz cycles; 1 cycle = 5 ns)" % (c["j_min"][0], c["j_max"][0], c["j_abs"][0]))
            log("SPACING_MIN_US %.3f" % (c["sp_min"][0] / 200e6 * 1e6))
    b.s.close()
    return best


def main():
    global logf
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True)
    ap.add_argument("--log")
    ap.add_argument("--rates", default="20,60,100,150,200,225,250,260,270,280,290,300")
    a = ap.parse_args()
    a.rates = [float(x) for x in a.rates.split(",")]
    if a.log:
        logf = open(a.log, "w")
    log("grblHAL on LP-AM13E230, %s" % time.strftime("%Y-%m-%d %H:%M:%S"))
    run(a)
    log("RESULT passed=%d failed=%d" % (passed, failed))
    sys.exit(0 if failed == 0 else 1)


if __name__ == "__main__":
    main()
