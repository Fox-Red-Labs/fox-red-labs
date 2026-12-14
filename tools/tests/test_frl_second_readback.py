"""frl's OpenOCD write path: when OpenOCD's own verify fails after "Programming Finished", one read-only compare from a fresh halt decides.
Only an exact match passes; a real mismatch, and a write that never finished, still stop with their error codes."""
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "frl"))
import core      # noqa: E402
import target    # noqa: E402

BOARD = {"target": {}}
FINISHED_BAD = "** Programming Started **\n** Programming Finished **\n** Verify Started **\nError: checksum mismatch - attempting binary compare\n** Verify Failed **\n"


class SecondReadBack(unittest.TestCase):
    def program(self, first_out, verify):
        calls = []

        def fake_run(board, serial, cmds, timeout=120, halt_ok=True):
            calls.append(cmds)
            return (1, first_out) if any("program" in c for c in cmds) else (0, "")
        with mock.patch.object(target, "run", fake_run), mock.patch.object(target, "verify_image", lambda b, s, i: verify), \
             mock.patch("dslite_path.chosen", lambda b: False):
            return target.program(BOARD, "X", "img.out"), calls

    def test_an_exact_second_read_back_passes_and_restarts_the_program(self):
        out, calls = self.program(FINISHED_BAD, (True, "verified 100 bytes"))
        self.assertIn("second read-back from a halt: Verified OK", out)
        self.assertEqual(calls[-1], ["reset run"])

    def test_a_second_read_back_that_differs_is_still_e032(self):
        with self.assertRaises(core.Stop) as c:
            self.program(FINISHED_BAD, (False, "contents differ"))
        self.assertEqual(c.exception.result["code"], "FRL-E032")

    def test_a_write_that_did_not_finish_is_never_rescued(self):
        with self.assertRaises(core.Stop) as c:
            self.program("** Programming Started **\n", (True, "verified"))
        self.assertEqual(c.exception.result["code"], "FRL-E033")


if __name__ == "__main__":
    unittest.main()
