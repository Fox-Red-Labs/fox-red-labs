#!/usr/bin/env python3
"""Run the liquid-dsp image on the LP-AM13E230 and compare every block with the Mac build of the same test file.

  ld_host.py --serial <probe serial> --ref <ld_ref binary> [--tag run1]

The image prints R (summary), D (output words as IEEE bit patterns), P (extra timings) and B (begin, end) lines after a 'R' byte.
The Mac binary prints the same lines with 0 cycles. A block passes when max|board - mac| / max|mac| is within its tolerance
(tolerances and reasons: EXPECTATION.txt). Port: /dev/cu.usbmodem<serial>1, found by probe serial only.
"""
import argparse, struct, subprocess, sys, time
import serial

TOL = {  # normalized error bound per block; 0.0 = exact
    "firdes_kaiser": 1e-5, "firfilt_rrrf": 1e-5, "iirfilt_rrrf": 1e-4, "nco_crcf_mix_up": 1e-5, "nco_crcf_mix_down": 1e-5,
    "fft_256": 1e-5, "fft_240": 1e-5, "agc_crcf": 1e-4, "agc_crcf_final": 1e-4,
    "qpsk_mf_out": 1e-5, "qpsk_tx_iq": 1e-5, "qpsk_rx_symbols": 0.0, "qpsk_errors": 0.0,
}
GROUP = [("1 FIR and Kaiser design", ["firdes_kaiser", "firfilt_rrrf"]), ("2 IIR Butterworth", ["iirfilt_rrrf"]),
         ("3 NCO and mixer", ["nco_crcf_mix_up", "nco_crcf_mix_down"]), ("4 FFT", ["fft_256", "fft_240"]),
         ("5 AGC", ["agc_crcf", "agc_crcf_final"]), ("6 QPSK round trip", ["qpsk_mf_out", "qpsk_tx_iq", "qpsk_rx_symbols", "qpsk_errors"])]


def parse(text):
    blocks, extra = {}, {}
    for ln in text.splitlines():
        t = ln.split()
        if not t:
            continue
        if t[0] == "R":
            kv = dict(x.split("=", 1) for x in t[2:] if "=" in x)
            blocks[t[1]] = {"n": int(kv["n"]), "crc": kv["crc"], "cyc": int(kv["cyc"]), "units": int(kv["units"]), "unit": kv["unit"], "per": kv["per"], "words": [], "line": ln}
        elif t[0] == "D":
            blocks[t[1]]["words"] += [int(w, 16) for w in t[3:]]
        elif t[0] == "P":
            extra[t[1]] = int(t[2].split("=")[1])
    return blocks, extra


def floats(words):
    return struct.unpack("<%df" % len(words), struct.pack("<%dI" % len(words), *words))


def board_run(port, baud=2000000):
    s = serial.Serial(port, baud, timeout=2)
    s.reset_input_buffer()
    out = {}
    def cmd(c, until):
        s.reset_input_buffer()
        s.write(c)
        buf, t0 = b"", time.time()
        while time.time() - t0 < 60:
            buf += s.read(4096)
            if until in buf:
                return buf.decode(errors="replace")
        raise IOError("timeout waiting for %r after %r; got %r" % (until, c, buf[-200:]))
    info = cmd(b"I", b"K\n")
    run = cmd(b"R", b"B end\nK\n")
    stk = cmd(b"S", b"K\n")
    s.close()
    return info.strip(), run, stk.strip()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--serial", required=True)
    ap.add_argument("--ref", required=True)
    ap.add_argument("--tag", default="run1")
    a = ap.parse_args()
    print("liquid-dsp on LP-AM13E230 vs Mac build, %s, %s" % (a.tag, time.strftime("%Y-%m-%d %H:%M:%S")))
    ref_txt = subprocess.run([a.ref], capture_output=True, text=True, check=True).stdout
    info, run, stk = board_run("/dev/cu.usbmodem%s1" % a.serial)
    print(info); print(stk)
    bb, bx = parse(run)
    rb, rx = parse(ref_txt)
    fails, total = 0, 0
    print("%-34s %6s %-9s %-7s %10s %9s %8s" % ("block", "words", "bit-equal", "pass", "norm.err", "cycles", "per unit"))
    for gname, names in GROUP:
        print(gname)
        for nm in names:
            total += 1
            if nm not in bb or nm not in rb or bb[nm]["n"] != rb[nm]["n"] or len(bb[nm]["words"]) != bb[nm]["n"]:
                print("%-34s MISSING or short" % nm); fails += 1; continue
            a_, b_ = floats(bb[nm]["words"]), floats(rb[nm]["words"])
            same = sum(1 for x, y in zip(bb[nm]["words"], rb[nm]["words"]) if x == y)
            scale = max(abs(v) for v in b_) or 1.0
            err = max(abs(x - y) for x, y in zip(a_, b_)) / scale
            ok = (err <= TOL[nm]) if TOL[nm] > 0 else (same == len(a_))
            if not ok:
                fails += 1
            print("%-34s %6d %4d/%-4d %-7s %10.3e %9d %6s %s%s" % (nm, bb[nm]["n"], same, len(a_), "PASS" if ok else "FAIL", err, bb[nm]["cyc"],
                  bb[nm]["per"] if bb[nm]["units"] else "-", bb[nm]["unit"] if bb[nm]["units"] else "", "  (tol %g)" % TOL[nm] if TOL[nm] else "  (exact)"))
    print("extra timings (cycles):", ", ".join("%s=%d" % kv for kv in bx.items()))
    e = floats(bb["qpsk_errors"]["words"]); r = floats(rb["qpsk_errors"]["words"])
    print("QPSK symbol errors: board %d of %d, Mac %d of %d" % (e[0], e[1], r[0], r[1]))
    print("summary lines from the board:")
    for b in bb.values():
        print("  " + b["line"])
    print("%s: %d of %d blocks pass" % (a.tag, total - fails, total))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
