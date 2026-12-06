#!/usr/bin/env python3
"""Drive the Speex image on the LP-AM13E230 over its UART and compare it with the Mac build of the same code.

  speex_host.py --serial <probe serial> --ref <speex_ref binary> --scratch <dir> --tag run1 [--mode fixed|float] [--grid-frames 100]

Proof (fixed mode): for each configuration in PROOF the whole 4 s clip (200 frames of 20 ms) is streamed to the board; the packet the board returns for
every frame must equal the packet of the Mac build, and the samples the board decodes from those packets must equal the Mac build's decoded samples.
Also reported per configuration: bit rate and segmental SNR of the decoded audio against the input (computed here, on the Mac).
Grid: narrowband and wideband at every quality and several complexities, the first --grid-frames frames of the clip, same equality checks; the cycle counts
the board measured around each encode and decode (DWT counter, not the USB link) give percent of real time.
Float mode: the same loop against the floating-point image; the packets are compared with the Mac float build and reported, not required to match.
The port is found by probe serial only: /dev/cu.usbmodem<serial>1.
"""
import argparse, pathlib, struct, subprocess, sys, time
import numpy as np
import serial
from scipy.signal import resample_poly

HERE = pathlib.Path(__file__).resolve().parent
CLIP = HERE.parent / "clip" / "speech16k.raw"
# (name, wide, quality, complexity)
PROOF = [("nb-q0-c3", 0, 0, 3), ("nb-q2-c3", 0, 2, 3), ("nb-q5-c3", 0, 5, 3), ("nb-q8-c3", 0, 8, 3), ("nb-q10-c3", 0, 10, 3),
         ("nb-q5-c1", 0, 5, 1), ("nb-q5-c10", 0, 5, 10), ("wb-q3-c3", 1, 3, 3), ("wb-q6-c3", 1, 6, 3), ("wb-q9-c3", 1, 9, 3)]
GRID_NB_C = [1, 2, 3, 5, 8, 10]
GRID_WB_C = [1, 3, 5, 10]


class Dev:
    def __init__(self, serial_no, baud=2000000):
        self.s = serial.Serial(f"/dev/cu.usbmodem{serial_no}1", baud, timeout=10)
        self.s.reset_input_buffer()

    def _read(self, n):
        b = self.s.read(n)
        if len(b) != n:
            raise IOError("timeout: got %d of %d" % (len(b), n))
        return b

    def txn(self, cmd, payload=b""):
        c = ord(cmd)
        ck = (c + (len(payload) & 255) + (len(payload) >> 8) + sum(payload)) & 0xFFFF
        self.s.write(bytes([0xA5, c]) + struct.pack("<H", len(payload)) + payload + struct.pack("<H", ck))
        h = self._read(4)
        if h[0] != 0x5A:
            raise IOError("bad reply start %r" % h)
        st, n = h[1], h[2] | h[3] << 8
        body = self._read(n)
        rk = struct.unpack("<H", self._read(2))[0]
        if rk != (st + (n & 255) + (n >> 8) + sum(body)) & 0xFFFF:
            raise IOError("reply checksum")
        if st:
            raise IOError("board status %d for %r" % (st, cmd))
        return body

    def info(self):
        clk, stack, heap, fixed = struct.unpack("<4I", self.txn("I"))
        return dict(clk=clk, stack=stack, fixed=fixed)

    def open(self, wide, q, cx, vbr=0):
        f, e, d, hp, cyc = struct.unpack("<5I", self.txn("N", bytes([wide, q, cx, vbr])))
        return dict(frame=f, enc=e, dec=d, heap_peak=hp, open_cycles=cyc)

    def enc(self, pcm):
        b = self.txn("E", pcm.astype("<i2").tobytes())
        return struct.unpack("<I", b[:4])[0], b[4:]

    def dec(self, pkt):
        b = self.txn("Y", pkt)
        return struct.unpack("<I", b[:4])[0], np.frombuffer(b[4:], "<i2")

    def hwm(self):
        return struct.unpack("<I", self.txn("H"))[0]

    def counter(self):
        return struct.unpack("<I", self.txn("C"))[0]


def ref_run(ref, wide, q, cx, inraw, scratch, name, maxf):
    pk, pc = scratch / (name + ".pkt"), scratch / (name + ".pcm")
    r = subprocess.run([str(ref), str(wide), str(q), str(cx), "0", str(inraw), str(pk), str(pc), str(maxf)], capture_output=True, text=True)
    if r.returncode:
        raise RuntimeError("reference failed for %s: %d" % (name, r.returncode))
    raw = pk.read_bytes(); pkts, i = [], 0
    while i < len(raw):
        n = raw[i]; pkts.append(raw[i + 1:i + 1 + n]); i += 1 + n
    return pkts, np.fromfile(pc, "<i2"), r.stdout.strip()


def seg_snr(x, y, frame):
    """Segmental SNR in dB: mean over frames of 10 log10(signal / error), each frame clamped to -10..35 dB, frames with signal energy under 1e-4 of full scale
    skipped. y is aligned to x by the delay (0 to 400 samples) that gives the largest correlation; returns (snr, delay)."""
    x = x.astype(np.float64); y = y.astype(np.float64)
    best, delay = -1e30, 0
    for d in range(0, 400):
        n = min(len(x), len(y) - d)
        c = np.dot(x[:n], y[d:d + n])
        if c > best:
            best, delay = c, d
    n = min(len(x), len(y) - delay) // frame * frame
    xs, ys = x[:n].reshape(-1, frame), y[delay:delay + n].reshape(-1, frame)
    s = np.sum(xs ** 2, axis=1); e = np.sum((xs - ys) ** 2, axis=1)
    keep = s > 1e-4 * 32768.0 ** 2 * frame / 100.0
    v = 10 * np.log10(s[keep] / np.maximum(e[keep], 1e-9))
    return float(np.mean(np.clip(v, -10, 35))), delay


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--serial", required=True)
    ap.add_argument("--ref", required=True)
    ap.add_argument("--scratch", required=True)
    ap.add_argument("--tag", default="run1")
    ap.add_argument("--mode", default="fixed", choices=["fixed", "float"])
    ap.add_argument("--grid-frames", type=int, default=100)
    a = ap.parse_args()
    scratch = pathlib.Path(a.scratch); scratch.mkdir(parents=True, exist_ok=True)
    x16 = np.fromfile(CLIP, "<i2")
    x8 = np.round(np.clip(resample_poly(x16.astype(np.float64), 1, 2), -32768, 32767)).astype("<i2")
    raws = {0: scratch / "clip8k.raw", 1: scratch / "clip16k.raw"}
    x8.tofile(raws[0]); x16.tofile(raws[1])
    sig = {0: x8, 1: x16}
    dev = Dev(a.serial)
    info = dev.info()
    print("INFO", info)
    must = a.mode == "fixed"
    if must and not info["fixed"]:
        print("the board holds the float image; run with --mode float"); sys.exit(2)
    passed = failed = 0

    def check(ok, what):
        nonlocal passed, failed
        if ok: passed += 1
        else: failed += 1
        print(("PASS " if ok else "FAIL ") + what)

    # clock: the board's cycle counter against the host clock over 15 s; each counter read is placed at the midpoint of its own request and reply
    def stamp():
        ta = time.time(); c = dev.counter(); tb = time.time()
        return (ta + tb) / 2, c
    t0, c0 = stamp(); time.sleep(15.0); t1, c1 = stamp()
    hz = ((c1 - c0) & 0xFFFFFFFF) / (t1 - t0)
    err = (hz / info["clk"] - 1) * 100
    print("CLOCK counter_hz=%.0f nominal=%d error_percent=%.3f" % (hz, info["clk"], err))
    clk_hz = info["clk"]
    dev.hwm()
    stack_max = 0
    pkt_eq_tot = pkt_n_tot = pcm_eq_tot = pcm_n_tot = 0

    def run_cfg(name, wide, q, cx, maxf, quality_rows):
        nonlocal stack_max, pkt_eq_tot, pkt_n_tot, pcm_eq_tot, pcm_n_tot
        pkts, pcm_ref, line = ref_run(a.ref, wide, q, cx, raws[wide], scratch, a.tag + "_" + name, maxf)
        o = dev.open(wide, q, cx)
        fs = o["frame"]
        x = sig[wide]
        nf = min(len(pkts), len(x) // fs, maxf)
        pe = de = 0
        ecyc, dcyc, out, nbytes = [], [], [], 0
        for i in range(nf):
            c, p = dev.enc(x[i * fs:(i + 1) * fs])
            ecyc.append(c); nbytes += len(p)
            c2, y = dev.dec(p)
            dcyc.append(c2); out.append(y)
            pe += (p == pkts[i]); 
        pcm = np.concatenate(out)
        de = int(np.sum([np.array_equal(out[i], pcm_ref[i * fs:(i + 1) * fs]) for i in range(nf)]))
        hwm = dev.hwm(); stack_max = max(stack_max, hwm)
        dur = nf * fs / (8000.0 * (1 + wide))
        row = dict(name=name, kbps=nbytes * 8 / dur / 1000, ecyc=np.mean(ecyc), dcyc=np.mean(dcyc), emax=max(ecyc), dmax=max(dcyc), hwm=hwm,
                   enc_state=o["enc"], dec_state=o["dec"], frames=nf)
        budget = 0.02 * clk_hz
        row["enc_pct"] = 100 * row["ecyc"] / budget; row["dec_pct"] = 100 * row["dcyc"] / budget
        if quality_rows:
            snr, delay = seg_snr(x[:nf * fs], pcm, fs)
            row["snr"], row["delay"] = snr, delay
        pkt_eq_tot += pe; pkt_n_tot += nf; pcm_eq_tot += de; pcm_n_tot += nf
        if must:
            check(pe == nf, "%s packets equal Mac: %d of %d frames" % (name, pe, nf))
            check(de == nf, "%s decoded samples equal Mac: %d of %d frames" % (name, de, nf))
        else:
            print("INFO %s float packets equal Mac float build: %d of %d frames; decoded frames equal: %d of %d" % (name, pe, nf, de, nf))
        print("ROW " + " ".join("%s=%s" % (k, ("%.2f" % v if isinstance(v, float) else v)) for k, v in row.items()))
        return row

    if must:
        print("== PROOF: whole clip, 200 frames of 20 ms")
        for name, wide, q, cx in PROOF:
            run_cfg(name, wide, q, cx, 10 ** 9, True)
    print("== GRID: first %d frames, cycles per frame measured on the chip" % a.grid_frames)
    for wide, cxs in ((0, GRID_NB_C), (1, GRID_WB_C)):
        for q in range(0, 11):
            for cx in cxs:
                run_cfg("%s-q%d-c%d" % ("wb" if wide else "nb", q, cx), wide, q, cx, a.grid_frames, False)
    print("STACK high-water mark over all configurations: %d bytes of %d" % (stack_max, info["stack"]))
    print("FRAMES packets equal %d of %d, decoded equal %d of %d" % (pkt_eq_tot, pkt_n_tot, pcm_eq_tot, pcm_n_tot))
    check(abs(err) < 0.1, "clock within 0.1 percent (%.3f)" % err)
    print("passed=%d failed=%d" % (passed, failed))
    sys.exit(1 if failed else 0)


main()
