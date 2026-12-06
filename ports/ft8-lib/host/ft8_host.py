#!/usr/bin/env python3
"""Drive the FT8 image on the LP-AM13E230 over its UART and compare it with the Mac build of the same code.

  ft8_host.py --serial <probe serial> --ref <ft8_ref binary> --scratch <dir> [--tag run1]

Encode: every message in ENCODE_MSGS is encoded on the board and by the Mac build; the 79 tones must be identical (or both must refuse).
Decode: each test slot (upstream's recorded 12 kHz wav, decimated here to the image's sample rate) is streamed block by block through the board's
monitor step, then the board searches candidates and decodes. The set of messages must equal the Mac build's; it is also compared with upstream's
expected list, counting only expected messages whose eight tones fall inside the band the image keeps.
The port is found by probe serial only: /dev/cu.usbmodem<serial>1.
"""
import argparse, pathlib, struct, subprocess, sys, time
import serial
import ft8common as C

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parents[2]
WAV = REPO / "third-party/ft8_lib/test/wav"
SLOTS = ["191111_110130", "191111_110615", "20m_busy/test_01", "websdr_test5"]
ENCODE_MSGS = [
    "CQ DL7ACA JO40", "CQ K1ABC FN42", "K1ABC W9XYZ EN37", "W9XYZ K1ABC -15", "K1ABC W9XYZ R-07", "W9XYZ K1ABC RRR",
    "K1ABC W9XYZ RR73", "W9XYZ K1ABC 73", "CQ DX R6WA LN32", "CQ TEST K1ABC FN42", "G4ABC/P PA9XYZ JO22", "K1ABC/R W9XYZ +10",
    "TNX BOB 73 GL", "FREE TEXT MSG 12345", "CQ POTA N0CALL EM28", "<K1ABC> W9XYZ -01", "PJ4/K1ABC <W9XYZ> RR73", "QRZ DE K1ABC 73"]


class Dev:
    def __init__(self, serial_no, baud=2000000):
        self.s = serial.Serial(f"/dev/cu.usbmodem{serial_no}1", baud, timeout=20)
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
        return st, body

    def info(self):
        st, b = self.txn("I")
        k = ["ready", "rate", "block", "subblock", "nfft", "min_bin", "max_bin", "num_bins", "max_blocks", "tosr", "fosr", "wf_bytes", "fmin", "fmax", "clk"]
        return dict(zip(k, struct.unpack("<15I", b[:60])))

    def decode_all(self):
        st, b = self.txn("D")
        count, cyc = struct.unpack_from("<II", b, 0)
        pos, out = 8, []
        for _ in range(count):
            f, t, sc = struct.unpack_from("<ffh", b, pos)
            pos += 10
            e = b.index(0, pos)
            out.append((f, t, sc, b[pos:e].decode()))
            pos = e + 1
        return out, cyc


def matches(expected, got):
    return any(C.same_message(g, expected) for g in got)


def ref_run(ref, *args):
    r = subprocess.run([str(ref), *args], capture_output=True, text=True)
    return r.returncode, r.stdout.strip().splitlines()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--serial", required=True)
    ap.add_argument("--ref", required=True)
    ap.add_argument("--scratch", required=True)
    ap.add_argument("--tag", default="run")
    a = ap.parse_args()
    scratch = pathlib.Path(a.scratch)
    dev = Dev(a.serial)
    info = dev.info()
    print("INFO", info)
    assert info["ready"] == 1, "image did not allocate its monitor"
    rate, clk = info["rate"], info["clk"]
    period_cycles = 0.16 * clk
    passed = failed = 0

    def check(name, ok, detail=""):
        nonlocal passed, failed
        passed += ok
        failed += (not ok)
        print(("PASS " if ok else "FAIL ") + name + (" " + detail if detail else ""))

    # clock check: the board's cycle counter against the host's clock
    st, b0 = dev.txn("C"); t0 = time.time(); time.sleep(10.0); st, b1 = dev.txn("C"); t1 = time.time()
    cps = ((struct.unpack("<I", b1)[0] - struct.unpack("<I", b0)[0]) & 0xFFFFFFFF) / (t1 - t0)
    print("CLOCK counter_hz=%.0f nominal=%d error_percent=%.3f" % (cps, clk, 100 * (cps / clk - 1)))

    # encode
    enc_cycles = []
    for m in ENCODE_MSGS:
        rc, ref_out = ref_run(a.ref, "encode", m)
        refv = ref_out[0] if rc == 0 and ref_out and ref_out[0] != "ERR" else None
        st, body = dev.txn("E", m.encode())
        if st == 0:
            tones = "".join(str(x) for x in body[:79]); enc_cycles.append(struct.unpack_from("<I", body, 79)[0])
        else:
            tones = None
        check("encode [%s]" % m, tones == refv, "" if tones == refv else "board=%s mac=%s" % (tones, refv))

    # decode
    blk_max = 0; blk_sum = 0; blk_n = 0; find_cyc = []; dec_cyc = []
    tot_exp = tot_hit = 0
    for slot in SLOTS:
        wav = WAV / (slot + ".wav")
        raw = scratch / (slot.replace("/", "_") + ".raw")
        samples = C.prepare(wav, rate)
        samples.tofile(raw)
        nblk = len(samples) // info["block"]
        # Mac build
        rc, mac = ref_run(a.ref, "decode", str(raw))
        mac_rows = [(float(l.split("|")[0].split()[0]), float(l.split("|")[0].split()[1]), int(l.split("|")[0].split()[2]), l.split("|", 1)[1]) for l in mac]
        # board
        dev.txn("S")
        for i in range(nblk):
            blk = samples[i * info["block"]:(i + 1) * info["block"]].tobytes()
            st, body = dev.txn("B", blk)
            assert st == 0, "block status %d" % st
            c = struct.unpack("<I", body)[0]
            blk_max = max(blk_max, c); blk_sum += c; blk_n += 1
        st, body = dev.txn("F"); ncand, fc = struct.unpack("<II", body)
        rows, dc = dev.decode_all()
        find_cyc.append(fc); dec_cyc.append(dc)
        got = {C.norm(r[3]) for r in rows}
        macs = {C.norm(r[3]) for r in mac_rows}
        exact = sorted((round(r[0], 4), round(r[1], 4), r[2], C.norm(r[3])) for r in rows) == sorted((round(r[0], 4), round(r[1], 4), r[2], C.norm(r[3])) for r in mac_rows)
        check("decode %s board==Mac message set" % slot, got == macs, "board %d, Mac %d" % (len(got), len(macs)))
        print("     %s: lines identical incl. frequency, time and score: %s" % (slot, exact))
        exp = [(f, C.norm(m)) for f, m in C.parse_expected(WAV / (slot + ".txt")) if C.in_band(f, info["fmin"], info["fmax"])]
        allexp = C.parse_expected(WAV / (slot + ".txt"))
        hit = [m for f, m in exp if matches(m, got)]
        miss = [(f, m) for f, m in exp if not matches(m, got)]
        tot_exp += len(exp); tot_hit += len(hit)
        print("     %s: %d of %d expected in the band decoded (%d expected in all); candidates %d; find %.0f ms, decode %.0f ms"
              % (slot, len(hit), len(exp), len(allexp), ncand, 1000 * fc / clk, 1000 * dc / clk))
        for f, m in miss:
            print("     MISS %7.1f Hz  %s" % (f, m))
        for r in sorted(rows, key=lambda r: r[0]):
            if not any(C.same_message(C.norm(r[3]), m) for _, m in allexp):
                print("     EXTRA (not in upstream list) %7.1f Hz  %s" % (r[0], r[3]))
        check("decode %s ran" % slot, len(got) > 0)
    print("TIMING block_step_ms mean=%.2f max=%.2f symbol_period_ms=160 margin_x=%.0f" % (1000 * blk_sum / blk_n / clk, 1000 * blk_max / clk, period_cycles / blk_max))
    print("TIMING find_ms=%s decode_ms=%s slot_total_ms(find+decode)=%s encode_us_mean=%.0f"
          % ([round(1000 * c / clk) for c in find_cyc], [round(1000 * c / clk) for c in dec_cyc],
             [round(1000 * (x + y) / clk) for x, y in zip(find_cyc, dec_cyc)], 1e6 * sum(enc_cycles) / len(enc_cycles) / clk))
    print("INBAND total_expected=%d decoded=%d" % (tot_exp, tot_hit))
    print("RESULT %s passed=%d failed=%d" % (a.tag, passed, failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
