"""The CC23xx and CC27xx write retries DSLite's -2130 on its first write (tools/frl/lpf3.py program), with no board.

LP-EM-CC2755P10, 2026-12-08: 35 of 96 flashes stopped with DSLite -2130 on the first write at 0x0 and wrote nothing; the same call worked next time.
Any other failure must not be repeated: bytes may already be written."""
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "frl"))
import lpf3  # noqa: E402
from core import Stop, board_route  # noqa: E402

BOARD = board_route("cc2755p10")
FAIL_2130 = "Error: -2130 on write\nPT_LOAD[0]: 0 of 4096 bytes\n"
OK = "Success\n"


class Retry(unittest.TestCase):
    def run_program(self, replies):
        calls = iter(replies)
        with mock.patch.object(lpf3, "dslite", side_effect=lambda *a, **k: next(calls)) as d, \
                mock.patch.object(lpf3, "ccxml", return_value=Path("x.ccxml")), mock.patch.object(lpf3, "elf_loads", return_value=[(lpf3.hexint(w["start"]), 4) for w in BOARD["target"]["writable"] if w["name"].startswith("SCFG")]), \
                mock.patch.object(lpf3.time, "sleep"), mock.patch("sys.stderr"):
            try:
                out = lpf3.program(BOARD, "PROBE011", "img.out")
            except Stop as e:
                return d.call_count, e
            return d.call_count, out

    def test_first_write_failure_then_success_is_one_flash(self):
        n, out = self.run_program([(1, FAIL_2130), (1, FAIL_2130), (0, OK)])
        self.assertEqual(n, 3)
        self.assertIn("Success", out)

    def test_gives_up_after_five_attempts_with_e033(self):
        n, e = self.run_program([(1, FAIL_2130)] * 5)
        self.assertEqual(n, lpf3.WRITE_RETRIES + 1)
        self.assertIsInstance(e, Stop)
        self.assertEqual(e.result["code"], "FRL-E033")
        self.assertIn("5 times in a row", e.result["data"]["dslite"] if "data" in e.result else str(e.result))

    def test_other_failures_are_not_repeated(self):
        n, e = self.run_program([(1, "Error: -1170 CS_DAP_0\n"), (0, OK)])
        self.assertEqual(n, 1)
        self.assertIsInstance(e, Stop)

    def test_failure_after_bytes_were_written_is_not_repeated(self):
        n, e = self.run_program([(1, "Error: -2130\nPT_LOAD[0]: 2048 of 4096 bytes\n"), (0, OK)])
        self.assertEqual(n, 1)


if __name__ == "__main__":
    unittest.main()
