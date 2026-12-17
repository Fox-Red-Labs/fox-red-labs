#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Host unit test of the benchmark layer (src/th_tflm.cc) through the Mac builds made by host/build_vdut.sh.

  python3 tests/test_layer.py <folder holding vdut-kws, vdut-ad, vdut-ic, vdut-vww>

No board, no serial port, no packages beyond the standard library: each program is fed commands on stdin.
It checks what the runner relies on: the start-up lines, the replies to name, profile and timestamp, loading bytes in
several `db` commands, the two timestamps around the timed loop, the shape of the result line, the error replies, that the
same input gives the same result on every inference of a window (the input is restored before each one), and that the
microsecond readings never step back.
"""
import re, subprocess, sys, unittest

VDUT = sys.argv.pop(1) if len(sys.argv) > 1 else "out-work/vdut"
MODELS = {"kws": ("kws01", 490, 12), "ad": ("ad01", 2560, 1), "ic": ("ic01", 3072, 10), "vww": ("vww01", 27648, 2)}

def talk(model, commands):
    """Send commands (each gets the '%' terminator) and return the reply lines."""
    p = subprocess.run(["%s/vdut-%s" % (VDUT, model)], input="".join(c + "%" for c in commands).encode(), capture_output=True, timeout=120)
    return [l for l in p.stdout.decode().replace("\r", "").split("\n") if l]

def load_cmds(data):
    """The runner's way: `db load N`, then 31 bytes per `db` command as hex."""
    return ["db load %d" % len(data)] + ["db " + data[i:i + 31].hex() for i in range(0, len(data), 31)]

def pattern(n, seed):
    return bytes((i * 37 + seed * 101 + (i >> 5)) & 0xFF for i in range(n))

class Layer(unittest.TestCase):
    def test_startup_and_identity(self):
        for m, (ver, _, _) in MODELS.items():
            out = talk(m, ["name", "profile"])
            self.assertEqual(out[0], "m-timestamp-mode-performance", m)
            self.assertRegex(out[1], r"^m-lap-us-\d+$", m)
            self.assertIn("m-init-done", out, m)
            self.assertTrue(any(re.match(r"^m-name-dut-\[[^]]+]$", l) for l in out), m)     # the runner's own pattern
            self.assertIn("m-profile-[ULPMark for tinyML Firmware V0.0.1]", out, m)
            self.assertIn("m-model-[%s]" % ver, out, m)
            self.assertEqual(out[-1], "m-ready", m)
            self.assertFalse([l for l in out if l.startswith("e-")], m)

    def test_load_infer_result_shape(self):
        for m, (_, nbytes, nout) in MODELS.items():
            out = talk(m, load_cmds(pattern(nbytes, 1)) + ["infer 3 1"])
            self.assertIn("m-[Expecting %d bytes]" % nbytes, out, m)
            self.assertEqual(out.count("m-load-done"), 1, m)
            i = out.index("m-infer-start-3")
            self.assertEqual(out[i - 2:i], ["m-warmup-start-1", "m-warmup-done"], m)
            self.assertRegex(out[i + 1], r"^m-lap-us-\d+$", m)
            self.assertRegex(out[i + 2], r"^m-lap-us-\d+$", m)
            self.assertEqual(out[i + 3], "m-infer-done", m)
            r = re.match(r"^m-results-\[([^]]+)\]$", out[i + 4])                            # the runner's own pattern
            self.assertIsNotNone(r, m); assert r is not None
            vals = [float(v) for v in r.group(1).split(",")]
            self.assertEqual(len(vals), nout, m)
            self.assertTrue(all(re.match(r"^\d+\.\d{3}$", v) for v in r.group(1).split(",")), m)
            t0, t1 = int(out[i + 1][9:]), int(out[i + 2][9:])
            self.assertGreaterEqual(t1, t0, m)

    def test_same_input_same_result_every_inference(self):
        # One inference, and the last of eleven on the same loaded input, must print the same result.
        for m, (_, nbytes, _) in MODELS.items():
            cmds = load_cmds(pattern(nbytes, 2))
            a = [l for l in talk(m, cmds + ["infer 1 0"]) if l.startswith("m-results")]
            b = [l for l in talk(m, cmds + ["infer 6 5"]) if l.startswith("m-results")]
            self.assertEqual(a, b, m)

    def test_different_input_different_result(self):
        # The image model prints the same scores for several flat pictures, so try a few inputs and ask for two answers.
        for m, (_, nbytes, _) in MODELS.items():
            inputs = [bytes(nbytes), bytes([128]) * nbytes, pattern(nbytes, 3), bytes((i // 288 * 255 // 95) & 255 for i in range(nbytes))]
            seen = {tuple(l for l in talk(m, load_cmds(d) + ["infer 1 0"]) if l.startswith("m-results")) for d in inputs}
            self.assertGreaterEqual(len(seen), 2, m)

    def test_errors(self):
        out = talk("kws", ["bogus", "db", "db load 0", "db load 491", "db zz", "infer 0", "db 0"])
        self.assertIn("e-[Unknown command: bogus]", out)
        self.assertIn("e-[Command 'db' requires a subcommand]", out)
        self.assertIn("e-[Command 'db load' must be >0 bytes]", out)
        self.assertTrue(any("exceeds maximum" in l for l in out))
        self.assertIn("e-[Invalid hex digit 'zz']", out)
        self.assertIn("e-[Inference iterations must be >0]", out)
        self.assertIn("e-[Insufficent number of hex digits]", out)
        self.assertEqual(out.count("m-ready"), 8)        # one at start-up, one after each of the 7 commands: it never hangs

    def test_timestamps_never_step_back(self):
        out = talk("kws", ["timestamp"] * 200)
        t = [int(l[9:]) for l in out if l.startswith("m-lap-us-")]
        self.assertEqual(len(t), 201)
        self.assertEqual(t, sorted(t))

    def test_long_command_does_not_overrun(self):
        out = talk("kws", ["x" * 500, "name"])           # longer than the 80-byte command buffer
        self.assertTrue(any(re.match(r"^m-name-dut-\[[^]]+]$", l) for l in out))

if __name__ == "__main__":
    unittest.main(verbosity=1)
