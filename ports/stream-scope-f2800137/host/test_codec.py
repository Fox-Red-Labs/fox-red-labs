#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Host test: the C packer in scope/scope.c, compiled on this machine, against the Python codec in scope_read.py.
   python3 test_codec.py        (needs a C compiler named by $CC, default cc; no board, no pyserial)"""
import os
import re
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import scope_read as sr  # noqa: E402


class CodecAgainstC(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        d = cls.tmp.name
        exe = os.path.join(d, "test_scope")
        cc = os.environ.get("CC", "cc")
        scope = os.path.join(HERE, "..", "scope")
        subprocess.check_call([cc, "-std=c99", "-Wall", "-Wextra", "-Werror", "-fno-strict-aliasing", "-I" + scope,
                               os.path.join(HERE, "test_scope.c"), os.path.join(scope, "scope.c"), "-o", exe])
        cls.run_out = subprocess.run([exe, d], capture_output=True, text=True)
        cls.dir = d

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def read(self, name, mode="rb"):
        with open(os.path.join(self.dir, name), mode) as fh:
            return fh.read()

    def test_c_run_clean(self):
        self.assertEqual(self.run_out.returncode, 0, self.run_out.stdout + self.run_out.stderr)   # no byte above 0xFF, critical sections balanced

    def test_crc_check_value_and_frame_bytes(self):
        v = self.read("vectors.txt", "r")
        self.assertEqual(sr.crc16(b"123456789"), 0x29B1)                      # published check value of CRC-16/CCITT-FALSE
        self.assertIn("crc 29B1", v)
        c_frame = bytes.fromhex(re.search(r"^frame (.*)$", v, re.M).group(1))
        py = sr.pack_frame(0xFFFE, 2, 1, 2, 0, 0x01020304, 0xABCD, struct.pack("<HH", 0x1234, 0xFFEE))
        self.assertEqual(c_frame, py)

    def test_parser_resyncs_after_garbage_and_bad_crc(self):
        f = sr.pack_frame(1, 1, 1, 1, 0, 5, 0, b"\x34\x12")
        bad = bytearray(f); bad[-3] ^= 0x40
        s = sr.Session(); s.types = [sr.T_U16]
        s.feed(b"\x00\xA5\x00" + bytes(bad) + b"\x77" + f + f[:7]); s.feed(f[7:])
        self.assertEqual(s.frames, 2)
        self.assertEqual(s.parser.bad_crc, 1)
        self.assertEqual(s.samples[0][1], (0x1234,))

    def _expected_rows(self, name):
        rows = []
        for ln in self.read(name, "r").splitlines():
            p = ln.split()
            if p[0] in ("S", "R"):
                rows.append((int(p[1]), (int(p[2]), int(p[3]), int(p[4]), int(p[5]), float(p[6]))))
        return rows, self.read(name, "r").splitlines()[-1]

    def _check_rows(self, got, want):
        self.assertEqual(len(got), len(want))
        for (gi, gr), (wi, wr) in zip(got, want):
            self.assertEqual(gi, wi)
            self.assertEqual(gr[:4], wr[:4])
            self.assertAlmostEqual(gr[4], wr[4], places=5)

    def test_free_run_every_sample_arrives_exactly(self):
        s = sr.Session(); s.feed(self.read("free.bin"))
        want, end = self._expected_rows("free.exp")
        r = s.result()
        self.assertEqual((r["lost_frames"], r["bad_crc"], r["skipped_bytes"], r["sample_gaps"], r["dropped_samples"]), (0, 0, 0, 0, 0))
        self.assertGreater(len(want), 1500)
        self._check_rows(s.samples, want)
        self.assertEqual(s.users, [[0xBEEF, 1, 0xFFFF]])                            # the user frame went out between data frames, sequence unbroken
        self.assertEqual(s.desc["decim"], 3)
        self.assertEqual(s.desc["types"], [1, 2, 3, 4, 5])
        self.assertIn("drops 0", end)

    def test_full_ring_drops_samples_and_counts_them(self):
        s = sr.Session(); s.feed(self.read("drops.bin"))
        want, end = self._expected_rows("drops.exp")
        m = re.search(r"drops (\d+)", end)
        self.assertGreater(int(m.group(1)), 100)                                  # the test really overran the ring
        self.assertEqual(s.result()["dropped_samples"], int(m.group(1)))          # the header's drop count is the chip's count
        self.assertEqual((s.lost_frames, s.parser.bad_crc), (0, 0))
        self._check_rows(s.samples, want)                                          # what was stored arrives intact and in order

    def test_triggered_captures_reach_the_csv(self):
        s = sr.Session(); s.feed(self.read("trig.bin"))
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "t.csv"); sr.write_csv(p, s)
            with open(p) as fh:
                lines = fh.read().splitlines()
        self.assertTrue(lines[0].startswith("capture,from_trigger,ch0"))
        self.assertEqual(len(lines), 1 + 3 * 36)
        self.assertTrue(lines[1].startswith("0,-10,"))
        self.assertEqual(sum(1 for x in lines if x.split(",")[1] == "0"), 3)

    def test_triggered_captures(self):
        s = sr.Session(); s.feed(self.read("trig.bin"))
        want, _ = self._expected_rows("trig.exp")
        self.assertEqual(len(s.captures), 3)
        got = []
        for trig_idx, rows in s.captures:
            self.assertEqual(trig_idx, 10)
            self.assertEqual(len(rows), 36)                                       # 10 before, the trigger sample, 25 after
            self.assertLess(rows[trig_idx - 1][1], 0)                              # rising through 0 on channel 1
            self.assertGreaterEqual(rows[trig_idx][1], 0)
            got.extend(rows)
        self.assertEqual(len(got), len(want))
        for g, (_, w) in zip(got, want):
            self.assertEqual(g[:4], w[:4])
        self.assertEqual((s.lost_frames, s.parser.bad_crc), (0, 0))

    def test_pre_trigger_samples_are_all_there(self):
        s = sr.Session(); s.feed(self.read("pre.bin"))
        self.assertGreaterEqual(len(s.captures), 5)
        for trig_idx, rows in s.captures:
            self.assertEqual(trig_idx, 20)                                        # all 20 samples before the trigger, every capture
            self.assertEqual(len(rows), 26)                                       # 20 before, the trigger sample, 5 after
            self.assertLess(rows[trig_idx - 1][1], 0)
            self.assertGreaterEqual(rows[trig_idx][1], 0)
        self.assertEqual((s.lost_frames, s.parser.bad_crc), (0, 0))

    def test_ramp_check_counts_missing_and_repeated(self):
        self.assertEqual(sr.ramp_check([0, 3, 6, 9], 3, 16), (0, 0, 0))
        self.assertEqual(sr.ramp_check([0, 3, 9, 12], 3, 16), (1, 0, 0))
        self.assertEqual(sr.ramp_check([0, 3, 3, 6], 3, 16), (0, 1, 0))
        self.assertEqual(sr.ramp_check([65532, 65535, 2], 3, 16), (0, 0, 0))     # wraps at 65,536


if __name__ == "__main__":
    unittest.main(verbosity=2)
