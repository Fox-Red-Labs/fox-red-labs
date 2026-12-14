"""frl identify with no --board (tools/frl/discover.py): parsing and matching, on OpenOCD output recorded on our
bench 2026-10-24, with no probe."""
import sys
import unittest
from unittest import mock
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "frl"))
import discover  # noqa: E402

MEM, JTAG = discover.tables()

SWD_G3519_ASLEEP = """Info : SWD DPIDR 0x6ba02477
Info : [chip.cpu] Examination succeed
0x41c40004: 00000000
Info : SWD DPIDR 0x6ba02477
Error: Failed to read memory at 0x80111004
"""
JTAG_CC1354 = "Info : JTAG tap: probe.tap tap/device found: 0x2bb7802f (mfg: 0x017 (Texas Instruments), part: 0xbb78, ver: 0x2)"
JTAG_GARBAGE = "Info : JTAG tap: probe.tap tap/device found: 0x55557fff (mfg: 0x7ff (<invalid>), part: 0x5557, ver: 0x5)"


class Registry(unittest.TestCase):
    def test_tables_carry_the_bench_families(self):
        for addr in (0x41C40004, 0x80111004, 0x60111004):
            self.assertIn(addr, MEM)
        self.assertTrue(all(a >= 0x10000 for a in MEM), "MSP430's 16-bit IDs are not SWD reads")
        self.assertIn(0x0BB7802F, JTAG)


class Parsing(unittest.TestCase):
    def test_a_dark_register_is_readable_and_a_missing_one_is_not(self):
        r = discover.readable(SWD_G3519_ASLEEP)
        self.assertEqual(r, {0x41C40004: 0})
        self.assertEqual(discover.parse_dpidr(SWD_G3519_ASLEEP), "0x6BA02477")

    def test_taps(self):
        self.assertEqual(discover.parse_taps(JTAG_CC1354), [0x2BB7802F])


class Matching(unittest.TestCase):
    def test_mspm0g3519_deviceid(self):
        hit = discover.match_mem({0x41C40004: 0x0BBA902F}, MEM)[0]
        self.assertEqual(hit["families"], ["MSPM0G"])
        self.assertIn("MSPM0G3519", hit["parts"])

    def test_am13_prototype_names_the_family_without_a_part(self):
        hit = discover.match_mem({0x60111004: 0x0000002F}, MEM)[0]
        self.assertTrue(any("AM13" in f for f in hit["families"]))
        self.assertFalse(hit["exact"])

    def test_a_non_ti_word_is_not_a_deviceid(self):
        self.assertEqual(discover.match_mem({0x41C40004: 0x12345678}, MEM), [])

    def test_cc1354_idcode_version_masked(self):
        tap = discover.match_jtag([0x2BB7802F], JTAG)[0]
        self.assertTrue(any("CC13x4" in f for f in tap["families"]))
        self.assertIn("CC1354P10", tap["parts"])

    def test_cc35_configuration_port_id(self):
        self.assertIn("CC3551E", discover.match_jtag([0x1BB9602F], JTAG)[0]["parts"])

    def test_c2000_partidh(self):
        self.assertIn(("F2800x (F280013x)", "TMS320F2800137"), discover.c28_ids()[0x06FF0500])

    def test_garbage_scan_is_not_ti(self):
        tap = discover.match_jtag(discover.parse_taps(JTAG_GARBAGE), JTAG)[0]
        self.assertFalse(tap["ti"])
        self.assertEqual(tap["families"], [])


class Matching5187(unittest.TestCase):
    def test_mspm0g5187_deviceid_names_the_part(self):
        """DEVICEID 0x0BBBC02F, read on the LP-MSPM0G5187 (2026-10-24), is in the registry."""
        hit = discover.match_mem({0x41C40004: 0x0BBBC02F}, MEM)[0]
        self.assertEqual(hit["families"], ["MSPM0G"])
        self.assertIn("MSPM0G5187", hit["parts"])
        self.assertTrue(hit["exact"])


class CoreNotAnswering(unittest.TestCase):
    """A debug port that answers (DPIDR) while no ID register reads: the JTAG scan and the C2000 read are not tried,
    because they leave an MSPM0 debug port refusing OpenOCD (error -615, 2026-12-08)."""

    def test_dpidr_without_an_id_stops_before_jtag_and_c2000(self):
        swd = {"tried": "swd", "dpidr": "0x6BA02477", "family_cfg": None, "hits": [], "ap_ids": []}
        with mock.patch.object(discover, "swd", return_value=swd), \
             mock.patch.object(discover, "lpf3", return_value={"tried": "lpf3", "part": None}), \
             mock.patch.object(discover, "jtag_scan") as jtag, mock.patch.object(discover, "dslite_c28") as c28:
            got = discover.identify("X")
        jtag.assert_not_called()
        c28.assert_not_called()
        self.assertTrue(got["core_dead"])
        self.assertEqual(got["family"], [])
        self.assertIn("core does not", got["how"])

    def test_no_dpidr_still_walks_jtag_and_c2000(self):
        swd = {"tried": "swd", "dpidr": None, "hits": [], "ap_ids": []}
        with mock.patch.object(discover, "swd", return_value=swd), \
             mock.patch.object(discover, "jtag_scan", return_value={"tried": "jtag", "taps": []}) as jtag, \
             mock.patch.object(discover, "lpf3", return_value={"tried": "lpf3", "part": None}), \
             mock.patch.object(discover, "dslite_c28", return_value={"tried": "dslite_c28", "partidh": None}) as c28:
            got = discover.identify("X")
        jtag.assert_called_once()
        c28.assert_called_once()
        self.assertFalse(got.get("core_dead"))

    def test_cc23_driver_probe_still_runs_after_a_dpidr(self):
        swd = {"tried": "swd", "dpidr": "0x6BA02477", "hits": [], "ap_ids": []}
        with mock.patch.object(discover, "swd", return_value=swd), \
             mock.patch.object(discover, "lpf3", return_value={"tried": "lpf3", "cfg": "target/ti_cc23xx.cfg", "part": "CC2340R5"}), \
             mock.patch.object(discover, "jtag_scan") as jtag:
            got = discover.identify("X")
        jtag.assert_not_called()
        self.assertEqual(got["part"], ["CC2340R5"])

    def test_ops_reports_frl_e008_not_e010(self):
        import ops, probes
        got = {"family": [], "part": [], "exact": False, "core_dead": True, "dpidr": "0x6BA02477", "steps": [],
               "how": "the debug port answers (SWD DPIDR 0x6BA02477) but the core does not: a reset loop or a bad image"}
        with mock.patch.object(probes, "select", return_value="X"), mock.patch.object(discover, "identify", return_value=got):
            r = ops.identify(probe="X")
        self.assertEqual(r["code"], "FRL-E008")
        self.assertEqual(r["outcome"], "failed")
        self.assertIn("mspm0_reconnect.sh", r["next"])


if __name__ == "__main__":
    unittest.main()
