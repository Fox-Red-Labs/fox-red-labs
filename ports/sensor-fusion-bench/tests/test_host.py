#!/usr/bin/env python3
"""Host tests of the sensor-fusion benchmark: Mac only, no board.

  tests/test_host.py <work folder>

Builds four variants of the Mac program into the work folder (host/build_host.sh), then checks them. The comparison
with the library author's own Python build runs when the imufusion package of the same version is installed
(pip install <the fetched Fusion folder>), and is skipped otherwise. Needs numpy. SPDX-License-Identifier: BSD-3-Clause"""
import json, os, struct, subprocess, sys, unittest

import numpy as np

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WORK = os.path.abspath(sys.argv.pop(1)) if len(sys.argv) > 1 else sys.exit(__doc__)
ROWS = 1024
BUILT = {}


def fusion_dir():
    repo = os.path.dirname(os.path.dirname(HERE))
    for d in (os.environ.get("FUSION_DIR"), os.path.join(repo, "third-party", "fusion"), os.path.join(HERE, "out-work", "fusion")):
        if d and os.path.isfile(os.path.join(d, "Fusion", "FusionAhrs.c")):
            return d
    sys.exit("Fusion not found: run ports/sensor-fusion-bench/fetch.sh")


def build(name, *flags):
    """Build one variant, run it, return (its JSON line, its trace as an array of shape [2, rows, 4] of uint32)."""
    if name not in BUILT:
        out = os.path.join(WORK, name)
        subprocess.run(["bash", os.path.join(HERE, "host", "build_host.sh"), out, *flags], check=True, capture_output=True)
        trace = os.path.join(out, "trace.bin")
        line = subprocess.run([os.path.join(out, "fb_host"), trace], check=True, capture_output=True, text=True).stdout
        BUILT[name] = (json.loads(line), np.fromfile(trace, dtype="<u4").reshape(2, ROWS, 4))
    return BUILT[name]


def table():
    data = np.genfromtxt(os.path.join(fusion_dir(), "Examples", "Python", "sensor_data.csv"), delimiter=",", skip_header=1)
    return data[:ROWS, 1:10].astype(np.float32)


class HostChecks(unittest.TestCase):
    def test_same_result_at_two_optimisation_levels(self):
        a, _ = build("ref")
        b, _ = build("o0", "-O0")
        for k in ("sum9", "sum6", "q9", "q6", "sink"):
            self.assertEqual(a[k], b[k], k)

    def test_quaternion_stays_unit_and_state_is_124_bytes(self):
        a, t = build("ref")
        self.assertLess(a["worst_norm_error_9axis"], 1e-3)
        self.assertEqual(a["state_bytes"], 124)
        q = t.view("<f4")
        self.assertTrue(np.all(np.abs(np.sqrt((q.astype(np.float64) ** 2).sum(axis=2)) - 1.0) < 1e-3))

    def test_table_holds_the_recorded_rows(self):
        words = []
        build("ref")
        with open(os.path.join(WORK, "ref", "fb_table.h")) as f:
            for line in f:
                if line.startswith("    0x"):
                    words.append([int(x.rstrip("u"), 16) for x in line.strip().rstrip(",").split(", ")])
        got = np.array(words, dtype="<u4").view("<f4")
        self.assertEqual(got.shape, (ROWS, 9))
        self.assertTrue(np.array_equal(got, table()))

    def test_fused_multiply_add_changes_only_the_last_bits(self):
        _, ref = build("ref")
        _, fma = build("fma", "-ffp-contract=on")
        differ = int(np.any(ref[0] != fma[0], axis=1).sum())
        worst = float(np.abs(ref.view("<f4").astype(np.float64) - fma.view("<f4")).max())
        self.assertGreater(differ, 0)       # so -ffp-contract=off matters for a bit-for-bit comparison
        self.assertLess(worst, 1e-5)

    def test_against_the_authors_python_build(self):
        try:
            import imufusion
        except ImportError:
            self.skipTest("imufusion is not installed")
        # the Python package is compiled with FUSION_USE_NORMAL_SQRT (its setup.py), so it is compared with that variant
        _, ref = build("sqrt", "-DFUSION_USE_NORMAL_SQRT")
        rows = table()
        for kind in (0, 1):
            ahrs = imufusion.Ahrs()
            got = np.empty((ROWS, 4), dtype=np.float32)
            for i, r in enumerate(rows):
                if kind == 0:
                    ahrs.update(r[0:3], r[3:6], r[6:9])
                else:
                    ahrs.update_no_magnetometer(r[0:3], r[3:6])
                got[i] = ahrs.get_quaternion()
            worst = float(np.abs(got.astype(np.float64) - ref[kind].view("<f4")).max())
            same = int(np.all(got.view("<u4") == ref[kind], axis=1).sum())
            print(f"\n  against imufusion, {'9-axis' if kind == 0 else '6-axis'}: {same} of {ROWS} updates bit-equal, largest difference {worst:.3g}")
            self.assertLess(worst, 1e-5)


if __name__ == "__main__":
    unittest.main(verbosity=2)
