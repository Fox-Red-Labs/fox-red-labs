"""Exercise the real composition against the reviewed TMDS62LEVM export."""
import csv
from decimal import Decimal as D
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

import check_compose as compose


class Coverage(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with (compose.verify_bound.HERE / "readings.csv").open() as stream:
            cls.rows = [r for r in csv.DictReader(stream) if int(r["addr7"], 0) == 0x40]

    def report(self, amps, rows=None):
        return compose.coverage(self.rows if rows is None else rows, D(amps),
                                D("0.020"), D("0.01"), D("0.020"))

    def test_load_exceeds_half_amp_example(self):
        c = self.report("0.5")
        self.assertEqual((c["over_at_nominal_R"], c["over_at_high_R"]), (4, 2))
        self.assertEqual(c["max_observed_abs_drop_mV"], 10.7075)
        self.assertEqual(c["max_observed_nominal_A"], 0.535375)
        self.assertAlmostEqual(c["min_allowance_covering_samples_A_at_low_R"], 10.7075 / 19.8)
        self.assertAlmostEqual(c["burden_ceiling_A_at_high_R"], 20 / 20.2)

    def test_range_choice_must_follow_tolerance(self):
        inputs = (D("4.09"), D("0.010"), D("0.01"), D("0.042"), D("0.001"))
        narrow = compose.limits(*inputs, 1)
        self.assertTrue(narrow["burden_within_limit"])
        self.assertEqual(narrow["upper_mV"], 41.309)
        self.assertFalse(narrow["below_positive_range"])
        self.assertFalse(compose.passes_limits(narrow))
        self.assertTrue(compose.passes_limits(compose.limits(*inputs, 0)))

    def test_coverage_needs_low_resistance_endpoint(self):
        self.assertTrue(self.report("0.535375")["covers_saved_nominal"])
        self.assertFalse(self.report("0.54")["covers_saved_across_tolerance"])
        self.assertTrue(self.report("0.75")["covers_saved_across_tolerance"])

    def test_reject_incomplete_or_narrow(self):
        with self.assertRaisesRegex(ValueError, "incomplete"):
            self.report("0.75", self.rows[:-1])
        with self.assertRaisesRegex(ValueError, "narrow"):
            self.report("0.75", [dict(self.rows[0], config="0x10")])


class Compose(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not os.getenv("FIRST_SPIN"):
            raise unittest.SkipTest("set FIRST_SPIN to a trusted First Spin checkout")
        cls.fs = Path(os.environ["FIRST_SPIN"])
        cls.case = cls.fs / compose.CASE
        if not (cls.case / "out/7-config.h").is_file():
            raise unittest.SkipTest("checkout predates fitted compose example")
        cls.binding = (cls.fs / compose.BINDING).read_bytes()
        cls.req = json.loads((cls.case / "requirement.json").read_bytes(), parse_float=D)

    def test_replay(self):
        result = compose.check(self.fs, self.case)
        self.assertEqual(result["replayed_core_samples"], 360)
        self.assertEqual(result["binding"], compose.bind.REVIEWED)

    def test_tolerance_boundary(self):
        for cap, within in (("0.01", False), ("0.02", False), ("0.0202", True)):
            req = dict(self.req, max_current_a=1, max_burden_v=D(cap))
            report = compose.assess(req, self.binding)
            self.assertEqual(report["upper_mV"], 20.2)
            self.assertEqual(report["burden_within_limit"], within)

    def test_range_independent_of_burden(self):
        req = dict(self.req, max_current_a=D("8.15"), max_burden_v=D("0.17"))
        report = compose.assess(req, self.binding)
        self.assertTrue(report["burden_within_limit"])
        self.assertEqual(report["upper_mV"], 164.63)
        self.assertFalse(report["below_positive_range"])

    def test_observer_refuses_the_positive_endpoint(self):
        for amps, passes in (("8.11086", True), ("8.11088", False)):
            req = dict(self.req, max_current_a=D(amps), max_burden_v=D("0.17"))
            report = compose.assess(req, self.binding)
            self.assertTrue(report["below_positive_range"])
            self.assertEqual(report["last_accepted_positive_mV"], 163.839375)
            self.assertEqual(report["within_observer_codes"], passes)
            report["observed_coverage"] = {"covers_saved_across_tolerance": True}
            self.assertEqual(compose.passes(report), passes)

    def test_register_step_at_lower_resistance(self):
        for goal, allowed in (("0.0000157", False), ("0.0000158", True)):
            report = compose.assess(dict(self.req, resolution_a=D(goal)), self.binding)
            self.assertEqual(report["register_step_within_request"], allowed)
            self.assertAlmostEqual(report["worst_register_step_A"] * 1e6, 15.78282828)
        for invalid in (None, True, 0, "0.001", D("NaN")):
            with self.assertRaises(ValueError):
                compose.assess(dict(self.req, resolution_a=invalid), self.binding)

    def test_wrong_transfer(self):
        for key, value in (("fixed_shunt_ohm", D("0.0162")), ("fixed_shunt_tolerance", None),
                           ("fixed_shunt_tolerance", 0), ("fixed_shunt_tolerance", D("-0.01")),
                           ("fixed_shunt_tolerance", 1), ("fixed_shunt_tolerance", "0.01"),
                           ("fixed_shunt_tolerance", True), ("fitted_address", "0x4c"),
                           ("bus_voltage_v", D("3.3"))):
            with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                compose.assess(dict(self.req, **{key: value}), self.binding)

    def test_edited_binding(self):
        doc = json.loads(self.binding)
        doc["buses"][0]["targets"][0]["measurement"]["shunt_ohm"] = 0.0162
        with self.assertRaisesRegex(ValueError, "binding"):
            compose.assess(self.req, json.dumps(doc).encode())

    def test_stale_macro(self):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            (case / "out").mkdir()
            (case / "requirement.json").write_bytes((self.case / "requirement.json").read_bytes())
            header = (self.case / "out/7-config.h").read_text()
            header += "\n#undef COMPOSE_INA228_SHUNT_OHM\n#define COMPOSE_INA228_SHUNT_OHM 0.0162\n"
            (case / "out/7-config.h").write_text(header)
            with self.assertRaises(subprocess.CalledProcessError):
                compose.check(self.fs, case)


if __name__ == "__main__":
    unittest.main()
