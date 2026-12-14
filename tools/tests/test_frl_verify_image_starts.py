"""`frl verify-image` leaves the program running. The compare halts the core (on the MSPM0 an attach halts it in the boot
ROM), so after a match the operation starts the application again; a mismatch or a failed start changes nothing else.
Seen on an LP-MSPM0G3519 on 2026-12-13: flash, verify-image, then 8 s of silence on the serial port until a reset."""
import contextlib
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "frl"))
import ops       # noqa: E402
import target    # noqa: E402


class VerifyImageStarts(unittest.TestCase):
    def run_op(self, same, start=None):
        started = []

        def fake_start(b, s):
            started.append(s)
            if start:
                raise start
        with tempfile.NamedTemporaryFile(suffix=".out") as f, \
             mock.patch.object(ops, "board_route", lambda b: {"target": {}}), \
             mock.patch.object(ops, "_probe_and_lock", lambda *a, **k: ("X", contextlib.nullcontext())), \
             mock.patch.object(target, "check_identity", lambda b, s: {}), \
             mock.patch.object(target, "verify_image", lambda b, s, i: (same, "verified" if same else "contents differ")), \
             mock.patch.object(target, "start", fake_start):
            fn = getattr(ops.verify_image, "__wrapped__", ops.verify_image)
            return fn("mspm0g3519", f.name), started

    def test_a_match_starts_the_program(self):
        res, started = self.run_op(True)
        self.assertTrue(res["ok"])
        self.assertEqual(started, ["X"])

    def test_a_mismatch_does_not_start_it(self):
        res, started = self.run_op(False)
        self.assertFalse(res["ok"])
        self.assertEqual(started, [])

    def test_a_failed_start_does_not_fail_the_compare(self):
        res, started = self.run_op(True, start=RuntimeError("no probe"))
        self.assertTrue(res["ok"])
        self.assertEqual(started, ["X"])


if __name__ == "__main__":
    unittest.main()
