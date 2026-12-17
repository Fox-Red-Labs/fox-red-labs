"""frl restore on an OpenOCD board: OpenOCD's own verify can fail after a finished write (its CRC routine errors, the
binary compare then reads a core that is not halted: LP-MSPM0G3507, restore ended FRL-E099 "target halted" with the flash exact).
The read-back compare that always follows decides: equal passes, a difference or a failed write still stops."""
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools" / "benchmark"), str(ROOT / "tools" / "frl")]
import backup  # noqa: E402

TRAP = ("Error: [mspm0x.cpu] error executing cortex_m crc algorithm\nError: checksum mismatch - attempting binary compare\n"
        "embedded:startup.tcl:1896: Error: ** Verify Failed **\ntarget halted")
WRITE_FAILED = "Error: Sector erase failed at 0x00000000\nembedded:startup.tcl:1711: Error: ** Programming Failed **"


class RestoreVerifyTrap(unittest.TestCase):
    def restore(self, ocd_error, readback_ok, tmp):
        tmp = Path(tmp)
        (tmp / "main-flash.bin").write_bytes(b"\0" * 8)
        region = {"name": "main flash", "restore": True, "file": "main-flash.bin", "addr": "0x0", "bytes": 8}
        tool = {"kind": "openocd", "script": "x", "route": "mspm0g3507"}
        calls = []

        def fake_ocd(script, serial, *cmds, route=None):
            calls.append(cmds)
            if any(c.startswith("program") for c in cmds) and ocd_error:
                raise RuntimeError(ocd_error)
            return "ok"

        def fake_verify(folder, serial, identity=None):
            (tmp / "verify.json").write_text('{"notes": []}')
            return readback_ok
        with mock.patch.object(backup, "check_folder", lambda f: tmp), \
             mock.patch.object(backup, "trusted_plan", lambda d, **k: ({"board": "x"}, [region], tool, None)), \
             mock.patch.object(backup, "check_file_hash", lambda d, r: None), \
             mock.patch.object(backup, "board_identity_spec", lambda b: {}), \
             mock.patch.object(backup, "ocd", fake_ocd), mock.patch.object(backup, "verify", fake_verify):
            return backup.restore(tmp, "S"), calls

    def test_a_failed_openocd_verify_passes_when_the_read_back_is_equal(self):
        import tempfile
        with tempfile.TemporaryDirectory() as t:
            log, calls = self.restore(TRAP, True, t)
        self.assertTrue(any("checked by the read-back" in x for x in log))
        self.assertEqual(calls[-1], ("reset run",))      # the core is started again before the read-back

    def test_a_failed_openocd_verify_with_a_different_read_back_is_refused(self):
        import tempfile
        with tempfile.TemporaryDirectory() as t, self.assertRaises(SystemExit) as c:
            self.restore(TRAP, False, t)
        self.assertIn("does not match the backup", str(c.exception))

    def test_a_failed_write_is_not_rescued(self):
        import tempfile
        with tempfile.TemporaryDirectory() as t, self.assertRaises(RuntimeError):
            self.restore(WRITE_FAILED, True, t)

    def test_a_clean_restore_is_unchanged(self):
        import tempfile
        with tempfile.TemporaryDirectory() as t:
            log, _ = self.restore(None, True, t)
        self.assertIn("OpenOCD program and verify done", log[0])


if __name__ == "__main__":
    unittest.main()
