"""Synthetic clock observations exercise the timing gate without a device."""
import unittest

import style_timing as timing


class Timing(unittest.TestCase):
    def setUp(self):
        self.rows = []
        for n in range(120):
            target = (n + 1) * timing.PERIOD
            style = timing.ORDER[n % 8]
            for i, (addr, reg) in enumerate(timing.READS):
                start = target + i * (400 if style == "split" else 300)
                self.rows.append(dict(slot=n, target_ns=target, style=style, addr7=hex(addr), reg=hex(reg),
                                      start_ns=start, split_read_ns=start+100 if style == "split" else "",
                                      end_ns=start+250, status="0", word="0x1"))

    def test_same_slot_cadence_can_hide_register_skew(self):
        offsets = timing.audit(self.rows)["request_start_offset_from_slot"]
        aux = {r["style"]: r["median_ns"] for r in offsets
               if r["addr7"] == "0x4c" and r["register"] == "VSHUNT"}
        self.assertEqual(aux, {"split": 4800, "combined": 3600})

    def test_missing_and_inconsistent_rows(self):
        with self.assertRaises(ValueError):
            timing.audit(self.rows[:-1])
        for i, patch in [(0, dict(reg="4")), (14, dict(split_read_ns="")),
                         (0, dict(split_read_ns=50000100)), (10, dict(status="1")),
                         (10, dict(end_ns=100000000)), (13, dict(start_ns=50000000)),
                         (14, dict(style="combined")), (28, dict(target_ns=150000001))]:
            with self.subTest(i=i, patch=patch), self.assertRaises(ValueError):
                rows = self.rows.copy()
                rows[i] = dict(rows[i], **patch)
                timing.audit(rows)
