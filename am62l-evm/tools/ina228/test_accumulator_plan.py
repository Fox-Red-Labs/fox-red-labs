"""Offline checks. No bus emulation or synthetic board measurements."""
from fractions import Fraction as F
import unittest

import accumulator_plan as ap


class AccumulatorPlan(unittest.TestCase):
    def test_scales(self):
        for mohm, q, e in ((20, F(1, 64000), F(1, 1250)), (100, F(1, 320000), F(1, 6250))):
            self.assertEqual(ap.scales(mohm, 0, 0xfb68, 4096), (q, e))
            self.assertEqual(q * mohm / 1000, F(1, 3_200_000))

    def test_ti_table_8_4(self):
        # Different shunt and calibration. 10 A / 2^19 A per current code.
        lsb = F(10, 2**19)
        self.assertEqual(1_132_462_080 * lsb, 21600)
        self.assertEqual(1_061_683_200 * F(256, 5) * lsb, 1036800)

    def test_refuse_unreviewed_settings(self):
        for args in ((20, 16, 0xfb68, 4096), (20, 0, 0x7b68, 4096), (20, 0, 0xfb68, 0),
                     (20, 0, 0xfb68, 4095), (40, 0, 0xfb68, 4096)):
            with self.subTest(args=args), self.assertRaises(ValueError):
                ap.scales(*args)

    def test_window_and_wrap_sensitivity(self):
        report = ap.plan()
        core, aux = (report["rails"][key] for key in ("VDD_CORE", "DVDD3V3"))
        self.assertAlmostEqual(core["days_from_zero_to_positive_charge_boundary"], 248.55135, places=5)
        self.assertAlmostEqual(aux["days_from_zero_to_energy_boundary"], 628436.00124, places=5)
        differences = [v for pairs in aux["snapshot_pair_deltas_mW"].values() for v in pairs]
        self.assertEqual(len(differences), 6)
        short, _, long = aux["window_sensitivity"]
        self.assertLess(min(differences), short["mW_per_energy_count"])
        self.assertGreater(min(differences), 10 * long["two_window_mW_for_two_counts"])
