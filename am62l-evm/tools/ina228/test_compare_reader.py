"""Offline regression. No SSH, probe, controller or system state required."""
from pathlib import Path
from tempfile import TemporaryDirectory
import csv
import unittest
from unittest.mock import patch

import compare_reader as reader
import context


class ReaderComparison(unittest.TestCase):
    def test_both_orders(self):
        output = reader.report()
        self.assertEqual(output["power_comparisons"],
                         dict(matched=1440, total=1440, absolute_tolerance_W=0.501e-9))
        for report in (output["sleep_first"], output["spin_first"]):
            self.assertEqual((report["matched"], report["total"]), (720, 720))
            self.assertEqual(len(report["groups"]), 12)
            self.assertEqual(sum(g["samples"] for g in report["groups"]), 720)

    def test_partial_and_duplicate_replay_refused(self):
        replay = reader.replay

        def one_rail(program, samples):
            return {64: replay(program, samples)[64]}

        with patch.object(reader, "replay", one_rail), self.assertRaisesRegex(ValueError, "360/720"):
            reader.compare(reader.HERE / "readings.csv")
        with patch.object(reader, "compare", return_value={"csv_sha256": "same"}), self.assertRaisesRegex(
                ValueError, "duplicate capture"):
            reader.report()

    def test_subset_sensitivity(self):
        pairs, aux = [], []
        for folder in (reader.HERE, reader.HERE / "bound"):
            report = reader.compare(folder / "readings.csv")
            pairs.extend(report["paired_sensitivity"])
            aux.extend(g for g in report["groups"] if g["rail"] == "DVDD3V3")
        self.assertEqual(len(pairs), 12)
        self.assertAlmostEqual(min(g["sample_min_mW"] for g in aux), 2.856016, places=5)
        self.assertAlmostEqual(max(g["sample_max_mW"] for g in aux), 4.450248, places=5)
        for rail, negative_halves, negative_parities in (("VDD_CORE", 0, 0), ("DVDD3V3", 4, 3)):
            rows = [p["spin_minus_sleep_mW"] for p in pairs if p["rail"] == rail]
            self.assertEqual(len(rows), 6)
            for values in rows:
                self.assertGreater(values["full"], 0)
                for a, b in (("first_30", "last_30"), ("even_n", "odd_n")):
                    self.assertAlmostEqual((values[a] + values[b]) / 2, values["full"])
            for keys, count in [(("first_30", "last_30"), negative_halves),
                                (("even_n", "odd_n"), negative_parities)]:
                self.assertEqual(sum(v[k] < 0 for v in rows for k in keys), count)

    def test_wrong_word_detected_before_rounding(self):
        samples = {64: [], 76: []}
        with (reader.HERE / "readings.csv").open() as f:
            for r in csv.DictReader(f):
                if r["phase"] == "sleep" and r["run"] == "1":
                    samples[int(r["addr7"], 0)].append(r)
        r = samples[76][20]
        r["shunt_word"] = hex(int(r["shunt_word"], 0) + 16)
        with self.assertRaisesRegex(ValueError, "DVDD3V3 sample 20"):
            reader.replay(reader.original(), samples)

    def test_unavailable_context(self):
        with TemporaryDirectory() as tmp:
            state = context.snapshot(Path(tmp))
            self.assertEqual(state["root_bus"], "unknown")
            self.assertIsNone(state["usb_device_runtime_counts"])

    def test_context_uses_mounted_device_and_counts_once(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            mount = root / "proc/self/mountinfo"
            mount.parent.mkdir(parents=True)
            mount.write_text("1 2 8:2 / / rw - ext4 /dev/root rw\n")
            link = root / "sys/dev/block/8:2"
            link.parent.mkdir(parents=True)
            for bus, target in (("usb", "../../devices/usb1/1-2/block/sda/sda2"),
                                ("mmc", "../../devices/mmc_host/mmc0/block/mmcblk0/mmcblk0p2"),
                                ("unknown", "../../devices/virtual/block/dm-0")):
                link.symlink_to(target)
                self.assertEqual(context.root_bus(root), bus)
                link.unlink()
            for name, value in (("usb1", "active"), ("1-1", "active"), ("1-1:1.0", "active"),
                                ("1-1.2", "suspended"), ("1-2", "resuming")):
                path = root / "sys/bus/usb/devices" / name / "power/runtime_status"
                path.parent.mkdir(parents=True)
                path.write_text(value)
            self.assertEqual(context.snapshot(root)["usb_device_runtime_counts"],
                             {"active": 1, "suspended": 1, "other_or_unknown": 1})


if __name__ == "__main__":
    unittest.main()
