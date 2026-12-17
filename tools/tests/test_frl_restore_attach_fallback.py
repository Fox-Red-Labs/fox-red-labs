"""frl restore when OpenOCD cannot attach (FRL-E006) but DSLite can: LP-AM13E230 with the nanoMODBUS image running, 2026-12-13
(OpenOCD read zero idcodes, 3 of 3 restores; DSLite connected). On a route with a complete DSLite erase setting the restore reads
the identity and writes main flash through DSLite and reads back through DSLite; any other route still ends in FRL-E006."""
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools" / "benchmark"), str(ROOT / "tools" / "frl")]
import backup  # noqa: E402
import core  # noqa: E402
import ops  # noqa: E402
import target  # noqa: E402

MAIN = {"name": "main flash", "restore": True, "file": "main-flash.bin", "addr": "0x0", "bytes": 32}
NONMAIN = {"name": "NONMAIN", "restore": False, "file": "NONMAIN.bin", "addr": "0x60100000", "bytes": 32}
TOOL = {"kind": "openocd", "script": "x", "route": "am13e230"}
BOARD = {"target": {"transport": "openocd", "dslite_ccxml": "x.ccxml", "dslite_erase": ["A=b"],
                    "writable": [{"name": "main flash", "start": "0x00000000", "end": "0x00080000"}]}}


class DsliteRestore(unittest.TestCase):
    def run_restore(self, regions, dslite_only=True, readback_ok=True):
        ocd_calls, ds, verified = [], [], []

        def fake_dslite(args, timeout=300):
            ds.append(args)
            return 0, "Success"

        def fake_verify(folder, serial, identity=None, dslite_only=False):
            verified.append(dslite_only)
            Path(folder, "verify.json").write_text('{"notes": []}')
            return readback_ok
        with tempfile.TemporaryDirectory() as t:
            d = Path(t)
            for r in regions:
                (d / r["file"]).write_bytes(bytes(range(32)))
            with mock.patch.object(backup, "check_folder", lambda f: d), \
                 mock.patch.object(backup, "trusted_plan", lambda dd, **k: ({"board": "x"}, regions, TOOL, None)), \
                 mock.patch.object(backup, "check_file_hash", lambda dd, r: None), \
                 mock.patch.object(backup, "board_identity_spec", lambda b: {}), \
                 mock.patch.object(backup, "_route", lambda tool: BOARD), \
                 mock.patch.object(backup, "ocd", lambda *a, **k: ocd_calls.append(a)), \
                 mock.patch.object(backup, "verify", fake_verify), \
                 mock.patch("dslite_path.ccxml", lambda b, s: "c.ccxml"), mock.patch("lpf3.dslite", fake_dslite), \
                 mock.patch("lock.ProbeLock", mock.MagicMock()):
                try:
                    res = backup.restore(d, "S", dslite_only=dslite_only)
                except SystemExit as e:
                    res = e
        return res, ocd_calls, ds, verified

    def test_main_flash_is_written_by_dslite_and_read_back_by_dslite(self):
        log, ocd_calls, ds, verified = self.run_restore([MAIN, NONMAIN])
        self.assertEqual(ocd_calls, [])                  # OpenOCD is never called
        self.assertEqual(len(ds), 1)
        self.assertTrue(any("DSLite wrote it" in x for x in log))
        self.assertEqual(verified, [True])
        self.assertNotIn("-r", ds[0])                    # the board is not started or reset by the write
        self.assertNotIn("-u", ds[0])

    def test_nonmain_is_never_passed_to_dslite(self):
        _, _, ds, _ = self.run_restore([MAIN, NONMAIN])
        self.assertEqual(len(ds), 1)
        self.assertFalse(any("60100000" in str(a).lower() for a in ds[0]))
        self.assertFalse(any("NONMAIN" in str(a) for a in ds[0]))

    def test_a_region_outside_the_writable_range_is_refused_even_when_flagged_restore(self):
        bad = dict(NONMAIN, restore=True)
        res, _, ds, _ = self.run_restore([bad])
        self.assertIsInstance(res, SystemExit)
        self.assertIn("REFUSED", str(res))
        self.assertEqual(ds, [])

    def test_a_different_read_back_is_refused(self):
        res, *_ = self.run_restore([MAIN], readback_ok=False)
        self.assertIsInstance(res, SystemExit)
        self.assertIn("does not match the backup", str(res))

    def test_a_route_without_a_complete_dslite_erase_setting_is_refused(self):
        board = {"target": dict(BOARD["target"], dslite_erase=[])}
        with mock.patch.object(backup, "_route", lambda tool: board):
            self.assertFalse(backup.dslite_fallback_ok(TOOL))


class OpsFallback(unittest.TestCase):
    def e006(self, msg="OpenOCD could not attach to the board on probe S"):
        try:
            core.stop("failed", "FRL-E006", msg, "x")
        except core.Stop as e:
            return e

    def call(self, ident_error, fallback_ok=True, transport="openocd"):
        board = {"target": dict(BOARD["target"], transport=transport), "kit": "K"}
        seen = {}

        def fake_restore(folder, serial, identity=None, dslite_only=False):
            seen["identity"], seen["dslite_only"] = identity, dslite_only
            return ["main flash: DSLite wrote it"]
        lk = mock.MagicMock()
        lk.__enter__ = lambda s: s
        lk.__exit__ = lambda *a: False
        fake_bk = mock.MagicMock()
        fake_bk.restore = fake_restore
        fake_bk.dslite_fallback_ok = lambda tool: fallback_ok

        def fake_check(b, serial, start=None):
            if ident_error:
                raise ident_error
            return {"deviceid": "0x0000002F"}
        with tempfile.TemporaryDirectory() as t:
            (Path(t) / "backup.json").write_text('{"board": "am13e230", "probe": "S"}')
            with mock.patch.dict(sys.modules, {"backup": fake_bk}), mock.patch.object(ops, "board_route", lambda b: board), \
                 mock.patch.object(ops, "_probe_and_lock", lambda *a: ("S", lk)), mock.patch.object(ops, "_stale", lambda *a: None), \
                 mock.patch.object(target, "check_identity", fake_check), \
                 mock.patch.object(target, "check_identity_dslite", lambda b, s: {"deviceid": "0x0000002F", "via": "dslite"}):
                res = ops.restore(t, probe="S")
        return res, seen

    def test_attach_failure_on_a_dslite_route_restores_through_dslite(self):
        res, seen = self.call(self.e006())
        self.assertTrue(res["ok"], res)
        self.assertTrue(seen["dslite_only"])
        self.assertEqual(seen["identity"]["via"], "dslite")

    def test_attach_failure_on_a_route_without_dslite_fallback_still_reports_e006(self):
        res, seen = self.call(self.e006(), fallback_ok=False)
        self.assertEqual(res["code"], "FRL-E006")
        self.assertEqual(seen, {})                       # nothing was written

    def test_access_denied_is_not_rescued(self):
        res, seen = self.call(self.e006("this user may not open probe S (OpenOCD: access denied)"))
        self.assertEqual(res["code"], "FRL-E006")
        self.assertEqual(seen, {})

    def test_a_wrong_board_is_not_rescued(self):
        try:
            core.stop("refused", "FRL-E005", "wrong chip", "x")
        except core.Stop as e:
            res, seen = self.call(e)
        self.assertEqual(res["code"], "FRL-E005")
        self.assertEqual(seen, {})

    def test_a_route_that_is_not_openocd_is_not_rescued(self):
        res, seen = self.call(self.e006(), transport="dss")
        self.assertEqual(res["code"], "FRL-E006")
        self.assertEqual(seen, {})

    def test_the_normal_path_is_unchanged(self):
        res, seen = self.call(None)
        self.assertTrue(res["ok"])
        self.assertFalse(seen["dslite_only"])


class DsliteIdentity(unittest.TestCase):
    def test_words_are_read_little_endian_and_matched(self):
        board = {"kit": "K", "printed": "p", "target": dict(BOARD["target"], identity={
            "addr": "0x60111000", "words": 3, "fields": ["traceid", "deviceid", "userid"],
            "deviceid_mask": "0x0FFFFFFF", "deviceid": "0x0BBE002F", "deviceid_any": ["0x0000002F"]})}

        def fake_dslite(args, timeout=300):
            Path(args[args.index("-o") + 1]).write_bytes(bytes(4) + bytes.fromhex("2f000000") + bytes(4))
            return 0, ""
        with mock.patch("dslite_path.ccxml", lambda b, s: "c.ccxml"), mock.patch("lpf3.dslite", fake_dslite), \
             mock.patch("lock.ProbeLock", mock.MagicMock()):
            self.assertEqual(target.check_identity_dslite(board, "S")["deviceid"], "0x0000002F")


if __name__ == "__main__":
    unittest.main()
