"""Check the documented assembly offline. Never open an actual controller."""
import contextlib
import csv
import io
import json
import runpy
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import check

HERE = Path(__file__).resolve().parent


class FittedCase(unittest.TestCase):
    def setUp(self):
        self.rails = [
            dict(address="0x40", refdes="R184", shunt_ohm=0.02, name="VDD_CORE", shunt_tol=0.01,
                 population="fitted", population_source="BOM row 147"),
            dict(address="0x4C", refdes="R197", shunt_ohm=0.1, name="DVDD3V3", shunt_tol=0.005,
                 population="fitted", population_source="BOM row 146"),
            dict(address="0x47", population="not_fitted")]
        self.case = dict(id="tmds62levm-rails", adc_config="0xFB68", adcrange=0, rails=self.rails)

    def compare(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "engineering.json"
            path.write_text(json.dumps({"fitted_cases": [self.case]}))
            return check.summarize(HERE / "bound/readings.csv", path)

    def test_only_compared_rails_need_shunts(self):
        self.assertEqual(self.compare()["checked_shunts"], {"VDD_CORE": "R184", "DVDD3V3": "R197"})

    def test_missing_or_conflicting_population(self):
        original = self.rails[0]
        for key, value in (("population", None), ("population", "unknown"), ("population", "not_fitted"),
                           ("population_source", " "), ("population_source", "unknown"),
                           ("refdes", "R197"), ("shunt_tol", 0), ("shunt_ohm", 0.0162)):
            self.rails[0] = dict(original, **{key: value})
            if value is None:
                del self.rails[0][key]
            with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                self.compare()

    def test_duplicate_or_missing_rail(self):
        self.rails.append(self.rails[1])
        with self.assertRaisesRegex(ValueError, "duplicate"):
            self.compare()
        self.rails.clear()
        with self.assertRaisesRegex(ValueError, "fitted"):
            self.compare()

    def test_settings_must_match_capture(self):
        self.case["adcrange"] = 1
        with self.assertRaisesRegex(ValueError, "mismatch"):
            self.compare()


class Population(unittest.TestCase):
    def test_legacy_sampler_skips_unpopulated_path(self):
        output = io.StringIO()
        with patch.object(sys, "argv", ["pwr.py", "1"]), \
                patch("os.open", return_value=101), patch("os.write"), \
                patch("fcntl.ioctl") as select, patch("os.read", side_effect=lambda fd, n: bytes(n)), \
                patch("time.time", side_effect=[0, 0, 2, 2]), patch("time.sleep"), \
                contextlib.redirect_stdout(output):
            runpy.run_path(str(HERE.parent / "pwr.py"))
        self.assertEqual({c.args[2] for c in select.call_args_list},
                         {0x40, 0x4c, 0x45, 0x4d, 0x49, 0x44, 0x46})
        self.assertIn("0x47", output.getvalue())
        self.assertIn("unavailable", output.getvalue())
        self.assertIn("LPDDR4_PMIC2", output.getvalue())

    def test_both_captures(self):
        for folder in (HERE, HERE / "bound"):
            report = check.summarize(folder / "readings.csv")
            for name, step in (("VDD_CORE", 15.625), ("DVDD3V3", 3.125)):
                with self.subTest(folder=folder, rail=name):
                    spacing, = report["rails"][name]["current_spacing"]
                    self.assertEqual(spacing["samples"], 360)
                    self.assertEqual(spacing["predicted_uA"], step)
                    self.assertEqual(spacing["min_distinct_saved_uA"], step)

    def test_pair_scatter_uses_run_means(self):
        # Independently decoded from the raw 24-bit words with exact fractions.
        for folder, delta, sd, gap, trimmed in [
                (HERE, 14.504913, 7.178990, 6.555118, [20.527, 6.481, 17.502]),
                (HERE / "bound", 19.434255, 8.356953, 12.960051, [28.533, 13.620, 17.297])]:
            report = check.summarize(folder / "readings.csv")
            core = report["rails"]["VDD_CORE"]
            pairs = core["paired"]
            self.assertEqual(pairs["pairs"], 3)
            self.assertAlmostEqual(pairs["mean_delta_mW"], delta, places=5)
            self.assertAlmostEqual(pairs["sample_sd_delta_mW"], sd, places=5)
            self.assertAlmostEqual(pairs["min_spin_minus_max_sleep_mW"], gap, places=5)
            self.assertEqual([round(v, 3) for v in pairs["delta_excluding_first_mW"]], trimmed)
            self.assertEqual(len(core["sleep"]["current_pp_by_run_mA"]), 3)
            self.assertLess(report["rails"]["DVDD3V3"]["sleep"]["mean_current_mA"], 1)

    def test_unpaired_group_is_not_silently_dropped(self):
        data = (HERE / "readings.csv").read_text()
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "extra.csv"
            path.write_text(data + data.splitlines()[1].replace("1,sleep,", "4,sleep,") + "\n")
            with self.assertRaisesRegex(ValueError, "comparison"):
                check.summarize(path)

    def test_multiple_of_step_is_insufficient(self):
        with (HERE / "readings.csv").open() as f:
            row = next(csv.DictReader(f))
        self.assertEqual(row["addr7"], "0x40")
        # A one-code error still lands exactly on both nominal current grids.
        row["current_a"] = f"{float(row['current_a']) + 15.625e-6:.9f}"
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "bad.csv"
            with path.open("w") as f:
                writer = csv.DictWriter(f, fieldnames=row.keys())
                writer.writeheader()
                writer.writerow(row)
            with self.assertRaisesRegex(ValueError, "current_a differs"):
                check.decode(path)


if __name__ == "__main__":
    unittest.main()
