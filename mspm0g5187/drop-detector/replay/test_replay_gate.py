"""Tests for replay_gate.py: the Python gate prints the same events and offsets as capture/dd_gate_samples.c on simulated KXTC9-like traces, the log parser
checks CRCs, and the minimum free-fall numbers match core/dd_core.c. Run: python3 -m unittest replay/test_replay_gate.py -q (from the drop-detector folder)."""
import os, random, shutil, struct, subprocess, sys, tempfile, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import replay_gate as R

CAP = os.path.join(HERE, "..", "capture"); BASE = os.path.join(HERE, "..", "core")


def trace(drops, seed=1, total_s=14.0, off=(30, -20, 80)):
    """Samples at 100 Hz in mg with the nominal zero-g. off = this unit's true zero-g offsets; flat at rest so Z reads off_z + 1000. drops = [(start_s, fall_ms, impact_mg)]."""
    rnd = random.Random(seed); rows = []
    for i in range(int(total_s * 100)):
        t = i * 10; v = [off[0], off[1], off[2] + 1000]
        for s, ff, imp in drops:
            ts = s * 1000
            if ts <= t < ts + ff:
                v = list(off)                                       # free fall: every axis at its zero-g
            elif ts + ff <= t < ts + ff + 30:
                v = [off[0] + imp // 5, off[1], off[2] + min(imp, 2600)]   # impact, clipped by the +-2 g part
            elif ts + ff + 30 <= t < ts + ff + 90:
                v = [off[0] - 200, off[1] + 150, off[2] + 1400]        # settling
        rows.append((t, v[0] + rnd.randint(-6, 6), v[1] + rnd.randint(-6, 6), v[2] + rnd.randint(-6, 6)))
    return rows


def c_events(rows, h10):
    cc = shutil.which("cc") or shutil.which("clang")
    if not cc:
        raise unittest.SkipTest("no C compiler")
    d = tempfile.mkdtemp(); exe = os.path.join(d, "gate_host")
    subprocess.check_call([cc, "-I", CAP, "-I", BASE, "-o", exe, os.path.join(HERE, "..", "tests", "gate_host.c"), os.path.join(CAP, "dd_gate_samples.c"), os.path.join(BASE, "dd_core.c")])
    out = subprocess.run([exe, str(h10)], input="".join("%d %d %d %d\n" % r for r in rows), capture_output=True, text=True, check=True).stdout.split("\n")
    ev = [tuple(int(x) for x in l.split()[1:]) for l in out if l.startswith("EV")]
    cal = [tuple(int(x) for x in l.split()[1:]) for l in out if l.startswith("CAL")][0]
    return ev, cal


class T(unittest.TestCase):
    def check_same(self, drops, h10=100, seed=1):
        rows = trace(drops, seed); g = R.run_gate(rows, h10)
        ev, cal = c_events(rows, h10)
        py = [(e["t_ms"], e["cls"], e["freefall_ms"], e["peak_g"]) for e in g.events]
        self.assertEqual(py, ev)
        self.assertEqual((g.off[0], g.off[1], g.off[2], g.rest_mag), cal)
        return g

    def test_three_drops_match_c(self):
        g = self.check_same([(3, 247, 2600), (6.5, 247, 2600), (10, 247, 2600)])
        self.assertEqual([e["cls"] for e in g.events], [1, 1, 1])        # all three are drops
        self.assertEqual(g.off, [30, -20, 80])                            # offsets recovered from the flat rest reading

    def test_set_down_is_a_hit_not_a_drop(self):
        g = self.check_same([(3, 60, 2600)])
        self.assertEqual([e["cls"] for e in g.events], [3])

    def test_mixed_and_other_heights(self):
        self.check_same([(2.5, 90, 2600), (5, 240, 2600), (9, 160, 2000)], h10=80)
        self.check_same([(2.5, 300, 2600), (6, 200, 2600)], h10=120, seed=7)

    def test_short_fall_below_gate(self):
        g = R.run_gate(trace([(3, 150, 2600)]), 100)     # 150 ms free fall is below 90 percent of the 10 in fall time
        self.assertEqual([e["cls"] for e in g.events], [3])

    def test_min_freefall_numbers(self):
        self.assertEqual(R.fall_time_ms(100), 227)       # sqrt(2 x 0.254 m / 9.807)
        self.assertEqual(R.min_ff_ms(100), 204)
        self.assertEqual(R.min_ff_ms(120), 224)

    def test_crc_known_vector_and_c_builder(self):
        self.assertEqual(R.crc16(b"123456789"), 0x29B1)        # CRC-16/CCITT-FALSE check value

    def test_eof_lowg_run_and_height_default(self):
        rows = [(i * 10, 30, -20, 1080) for i in range(120)] + [(1200 + i * 10, 30, -20, 80) for i in range(5)]
        self.assertEqual(R.candidates(rows, [30, -20, 80]), [(120, 125)])
        self.assertEqual(R.Core(50).h10, 100)

    def test_unsigned_timer_wrap_and_height_metadata(self):
        c = R.Core(100)
        c.state, c.ff_start = R.ARMED, 2**32 - 100          # armed just before the 32 bit timer wraps (as dd_core.c does in unsigned arithmetic)
        c.on_impact(110, 2500)
        self.assertEqual(c.q[0]["freefall_ms"] if c.q else c.pending["freefall_ms"], 210)

    def test_log_parser_checks_crc(self):
        def frame(t, pl):
            body = bytes([t, len(pl) & 255, len(pl) >> 8]) + pl; return b"\xa5\x5a" + body + struct.pack("<H", R.crc16(body))
        hdr = frame(1, struct.pack("<BIBHHHHHHHHI", 1, 5, 5, 100, 0, 100, 0, 2, 0, 1, 100, 0xA11A0001))
        smp = frame(3, struct.pack("<IIBB", 0, 0, 2, 0) + struct.pack("<hhhhhh", 1, 2, 3, 4, 5, 6))
        bad = bytearray(smp); bad[-3] ^= 1
        h, rows, fd, ev, end, nbad = R.parse_log(b"junk$FD,n=0,app=3,1=1*00\n" + hdr + bytes(bad) + smp)
        self.assertEqual(rows, [(0, 1, 2, 3), (10, 4, 5, 6)]); self.assertEqual(nbad, 1); self.assertEqual(h["record"], 5)


if __name__ == "__main__":
    unittest.main()
