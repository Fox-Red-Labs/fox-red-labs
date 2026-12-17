"""frl restore on the LP-AM13E230: OpenOCD's flash driver failed `frl restore` with "unexpected manufacturer ID in DID=0x00000000"
(the device ID reads 0 on the first read after reset halt) and with "Timeout waiting for flash command completion" (the erase after
it), in 2 of 3 restores on 2026-12-13. The restore repeats the OpenOCD write, then writes the same bytes with DSLite from a hex file."""
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools" / "benchmark"), str(ROOT / "tools" / "frl")]
import backup  # noqa: E402

DID0 = "Error: AM13: unexpected manufacturer ID in DID=0x00000000\nError: auto_probe failed\nError: ** Programming Failed **"
TIMEOUT = "Error: Timeout waiting for flash command completion\nError: Sector erase failed at 0x00000000\nError: ** Programming Failed **"
TOOL = {"kind": "openocd", "script": "x", "route": "am13e230"}
REGION = {"name": "main flash", "restore": True, "file": "main-flash.bin", "addr": "0x0", "bytes": 32}


def hex_data(text):
    out = bytearray()
    for ln in text.split():
        n, typ = int(ln[1:3], 16), int(ln[7:9], 16)
        assert sum(bytes.fromhex(ln[1:])) & 0xFF == 0, ln      # every record's checksum closes
        if typ == 0:
            out += bytes.fromhex(ln[9:9 + 2 * n])
    return bytes(out)


class Transient(unittest.TestCase):
    def write(self, errors, dslite_ok=True, has_dslite=True):
        errors = list(errors)
        calls = []

        def fake_ocd(script, serial, *cmds, route=None):
            calls.append(cmds)
            if any(c.startswith("program") for c in cmds) and errors:
                e = errors.pop(0)
                if e:
                    raise RuntimeError(e)
            return "ok"
        board = {"target": {"dslite_ccxml": "x.ccxml" if has_dslite else None, "dslite_erase": ["A=b"]}}
        ds = []

        def fake_dslite(args, timeout=300):
            ds.append(args)
            return (0, "Success") if dslite_ok else (1, "Error -1")
        with tempfile.TemporaryDirectory() as t, mock.patch.object(backup, "ocd", fake_ocd), \
             mock.patch.object(backup, "_route", lambda tool: board), mock.patch("dslite_path.ccxml", lambda b, s: "c.ccxml"), \
             mock.patch("lpf3.dslite", fake_dslite), mock.patch("lock.ProbeLock", mock.MagicMock()):
            d = Path(t)
            (d / "main-flash.bin").write_bytes(bytes(range(32)))
            try:
                res = backup.write_openocd_region(TOOL, "S", d, REGION)
            except RuntimeError as e:
                res = e
            hexf = d / "restore-main-flash.bin.hex"
            return res, calls, ds, hexf.read_text() if hexf.exists() else None

    def test_a_second_try_after_the_id_reads_zero_passes(self):
        (out, how), calls, ds, _ = self.write([DID0, None])
        self.assertIn("attempt 2", how)
        self.assertEqual(ds, [])

    def test_a_second_try_after_an_erase_timeout_passes(self):
        (out, how), calls, ds, _ = self.write([TIMEOUT, None])
        self.assertIn("attempt 2", how)

    def test_three_failures_fall_back_to_dslite_with_a_hex_of_the_backup(self):
        (out, how), calls, ds, hexf = self.write([DID0, TIMEOUT, DID0])
        self.assertIn("DSLite wrote it", how)
        self.assertEqual(len(ds), 1)
        self.assertEqual(hex_data(hexf), bytes(range(32)))
        self.assertNotIn("-u", ds[0])
        self.assertNotIn("-r", ds[0])
        self.assertEqual(calls[-1], ("reset run",))

    def test_a_failed_dslite_write_is_an_error_not_a_pass(self):
        res, *_ = self.write([DID0, DID0, DID0], dslite_ok=False)
        self.assertIsInstance(res, RuntimeError)

    def test_a_route_without_dslite_raises_the_last_openocd_error(self):
        res, *_ = self.write([DID0, DID0, DID0], has_dslite=False)
        self.assertIsInstance(res, RuntimeError)
        self.assertIn("DID=0x00000000", str(res))

    def test_a_route_whose_erase_scope_has_a_placeholder_never_takes_the_dslite_path(self):
        for erase in (["FlashEraseSelection=by range", "{range}"], []):
            board = {"target": {"dslite_ccxml": "x.ccxml", "dslite_erase": erase}}
            with mock.patch.object(backup, "_route", lambda tool: board):
                self.assertFalse(backup.dslite_fallback_ok(TOOL), erase)
        board = {"target": {"dslite_ccxml": "x.ccxml", "dslite_erase": ["FlashEraseSelection=Necessary Bank(s) Only"]}}
        with mock.patch.object(backup, "_route", lambda tool: board):
            self.assertTrue(backup.dslite_fallback_ok(TOOL))

    def test_another_error_is_not_retried(self):
        res, calls, ds, _ = self.write(["Error: some other failure"])
        self.assertIsInstance(res, RuntimeError)
        self.assertEqual(len(calls), 1)
        self.assertEqual(ds, [])

    def test_hex_spans_a_64k_boundary(self):
        data = bytes(range(256)) * 2
        self.assertEqual(hex_data(backup.bin_to_hex(data, 0xFF80)), data)


if __name__ == "__main__":
    unittest.main()
