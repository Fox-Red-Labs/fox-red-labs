# SPDX-License-Identifier: BSD-3-Clause
# Host test of scope_read.py against the C library: the C test prints a stream of frames, this parses it with the independent Python
# parser and checks every value, the CRC and the resynchronisation. Run: python3 test_scope.py <path to compiled test_scope binary>
import subprocess, sys, os, unittest, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scope_read as sr

BIN = sys.argv.pop(1) if len(sys.argv) > 1 else None

def vectors():
    out = subprocess.run([BIN, 'vectors'], capture_output=True, text=True, check=True).stdout.split('\n')
    meta = dict(zip(out[0].split()[::2], map(int, out[0].split()[1::2])))
    return meta, bytes.fromhex(out[1].split()[1])

class T(unittest.TestCase):
    def test_crc_vectors(self):
        self.assertEqual(sr.crc16(b'123456789'), 0x29B1)
        self.assertEqual(sr.crc16(b''), 0xFFFF)
        self.assertEqual(sr.crc16(b'\x00'), 0xE1F0)

    def test_stream_from_c(self):
        meta, stream = vectors()
        p = sr.Parser(); cap = sr.Capture()
        for h, w in p.feed(stream):
            cap.add(h, w)
        self.assertEqual((p.crc_errors, p.skipped), (0, 0))
        self.assertTrue(cap.complete)
        self.assertEqual(cap.errors, [])
        d = cap.desc
        self.assertEqual((d['nch'], d['decim'], d['rate_hz'], d['bits'], d['window'], d['trig_index']), (2, 2, 2900000, 12, 16, 4))
        # the C test fills frame n with ch0 = 1000 + 40 n, ch1 = 3000 - 7 n; the trigger frame is 2000/40 -> n = 25, window starts at 17
        self.assertEqual(meta['TRIG'], 25); self.assertEqual(meta['START'], 17); self.assertEqual(meta['LEN'], 32)
        self.assertEqual(len(cap.rows), 16)
        for o, row in enumerate(cap.rows):
            f0, f1 = 17 + 2 * o, 18 + 2 * o
            self.assertEqual(row[0], (1000 + 40 * f0 + 1000 + 40 * f1 + 1) // 2)
            self.assertEqual(row[1], (3000 - 7 * f0 + 3000 - 7 * f1 + 1) // 2)
        self.assertEqual(cap.drops, 5)
        # crossing: ch0 = 1960 at frame 24, 2000 at 25: the level is exactly the trigger frame value, so frac is 255/256 (clamped)
        self.assertEqual(d['frac_q8'], 255)

    def test_resync_and_corruption(self):
        meta, stream = vectors()
        rnd = random.Random(7)
        junk = bytes(rnd.randrange(256) for _ in range(300)) + b'\xa5\x5a\xa5' + b'OK\r\n'
        p = sr.Parser(); cap = sr.Capture()
        for h, w in p.feed(junk + stream + junk):
            cap.add(h, w)
        self.assertTrue(cap.complete); self.assertEqual(cap.errors, [])
        self.assertEqual(p.frames_ok, 2)
        # byte at a time
        p = sr.Parser(); n = 0
        for b in stream:
            n += len(p.feed(bytes([b])))
        self.assertEqual(n, 2)
        # one flipped bit in every position of the second frame is caught and never yields a frame with that content
        first = 14 + 2 + 15 + 2
        for pos in range(first, first + 20):
            bad = bytearray(stream); bad[pos] ^= 0x10
            p = sr.Parser(); got = p.feed(bytes(bad))
            self.assertLess(len(got), 2)

    def test_missing_frame_is_reported(self):
        meta, stream = vectors()
        first = 14 + 2 + 15 + 2
        p = sr.Parser(); cap = sr.Capture()
        for h, w in p.feed(stream[:first] + stream[first + (len(stream) - first) // 2:]):
            cap.add(h, w)
        self.assertTrue(cap.errors or not cap.complete)

if __name__ == '__main__':
    unittest.main(verbosity=1)
