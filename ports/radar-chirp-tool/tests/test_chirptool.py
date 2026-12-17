# SPDX-License-Identifier: BSD-3-Clause
"""Run from the tool folder: python3 -m unittest

Expected numbers are computed by hand in each test, with the formula written out. Constants: c = 3e8 m/s.
Vectors: the .cfg files that were run on the lab's IWRL6432BOOST, read from their place in the repository, and the worked
examples in TI SWRA754 and SWRA553A (cited per test).
"""
import os
import unittest

from chirptool import calc, cfg, design, explain

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
C = 3e8


def load(rel):
    lines = cfg.parse_file(os.path.join(REPO, rel))
    p, problems, _ = calc.params_from_lines(lines)
    assert p is not None, problems
    return p, problems, calc.derive(p)


class LabPeopleCount(unittest.TestCase):
    """iwrl6432boost/live/cfg/people-count-250ms.cfg: chirpComnCfg 16 0 0 128 4 28 0 / chirpTimingCfg 6 32 0 40 60.5 / frameCfg 2 0 200 64 250 0."""

    @classmethod
    def setUpClass(cls):
        cls.p, cls.problems, cls.d = load("iwrl6432boost/live/cfg/people-count-250ms.cfg")

    def test_sampling_and_bandwidth(self):
        fs = 100.0 / 16                                   # 6.25 MHz
        self.assertAlmostEqual(self.d["fs_mhz"], fs)
        t = 128 / fs                                      # 20.48 us
        self.assertAlmostEqual(self.d["t_samp_us"], 20.48)
        self.assertAlmostEqual(self.d["bw_mhz"], 40 * 20.48)  # 819.2 MHz = slope x time
        self.assertAlmostEqual(self.d["adc_start_us"], 32 / fs)  # 5.12 us

    def test_range(self):
        self.assertAlmostEqual(self.d["range_res_m"], 3e8 / (2 * 819.2e6), places=6)   # 0.18311 m
        self.assertAlmostEqual(self.d["range_bin_m"], 3e8 * 6.25e6 / (2 * 40e12 * 128), places=6)  # c fs / (2 S N) = 0.18311 m
        self.assertEqual(self.d["range_bins"], 64)
        self.assertAlmostEqual(self.d["range_bins_span_m"], 64 * 0.183105, places=3)    # 11.72 m
        self.assertAlmostEqual(self.d["range_max_m"], 0.45 * 6.25e6 * 3e8 / (2 * 40e12), places=4)  # long filter: 10.547 m

    def test_velocity_matches_the_files_own_tracker_line(self):
        fc = 60.5e9 + 819.2e6 / 2 + 5.12e-6 * 40e12       # start + B/2 + ADC start x slope = 61.1144 GHz
        self.assertAlmostEqual(self.d["fc_ghz"] * 1e9, fc, delta=1)
        vmax = 3e8 / (4 * fc * 200e-6)                    # c / (4 fc Tburst) = 6.136 m/s
        vres = 3e8 / (2 * 64 * fc * 200e-6)               # c / (2 N fc Tburst) = 0.19179 m/s
        self.assertAlmostEqual(self.d["vel_max_ms"], vmax, places=4)
        self.assertAlmostEqual(self.d["vel_res_ms"], vres, places=5)
        # the file's trackingCfg carries 61.4 (x0.1 m/s) and 191.8 (mm/s), from TI's profile
        self.assertAlmostEqual(self.d["vel_max_ms"], 6.14, delta=0.01)
        self.assertAlmostEqual(self.d["vel_res_ms"] * 1000, 191.8, delta=0.1)
        self.assertNotIn("trackingCfg", " ".join(t for _, t in self.d["msgs"]))

    def test_timing_and_duty(self):
        self.assertAlmostEqual(self.d["burst_idle_us"], 200 - 2 * (6 + 28))      # 132 us, the example in SWRA754 sec. 3 technique 2
        self.assertAlmostEqual(self.d["frame_active_us"], 64 * 200)             # 12.8 ms
        self.assertAlmostEqual(self.d["duty_active"], 12800 / 250000.0)         # 5.12 %
        self.assertAlmostEqual(self.d["duty_ramp"], 64 * 2 * 28 / 250000.0)     # ramps on 3584 us of 250 ms = 1.4336 %
        self.assertAlmostEqual(self.d["duty_adc"], 64 * 2 * 20.48 / 250000.0)

    def test_antennas(self):
        self.assertEqual(self.d["nvirt"], 2 * 3)
        self.assertEqual((self.d["ant_cols"], self.d["ant_rows"]), (4, 2))       # (0,0)(1,1)(0,2)(0,1)(1,2)(0,3): columns 0..3, rows 0..1
        lam = 3e8 / 61.1144e9
        import math
        self.assertAlmostEqual(self.d["az_res_deg"], math.degrees(lam / (4 * 2.418e-3)), places=2)   # 29.0 deg
        self.assertAlmostEqual(self.d["az_res_ti_rule_deg"], math.degrees(2 / 4.0), places=3)         # SWRA754: 2/N rad = 28.6 deg

    def test_only_the_known_warning(self):
        msgs = [t for lvl, t in self.d["msgs"]]
        self.assertEqual(len(msgs), 1)
        self.assertIn("decimator 16", msgs[0])   # 6.25 MHz is not on TI's validated list (S1 ValidDigSampRates)
        self.assertEqual(self.problems, [])


class LabPresence(unittest.TestCase):
    """iwrl6432boost/eval/cfg/PresenceDetect-fastclear.cfg (TI's PresenceDetect profile): 8 0 0 256 4 23 2 / 6 24 0 75 60.5 / 2 4 600 4 250 0."""

    @classmethod
    def setUpClass(cls):
        cls.p, cls.problems, cls.d = load("iwrl6432boost/eval/cfg/PresenceDetect-fastclear.cfg")

    def test_numbers(self):
        self.assertAlmostEqual(self.d["fs_mhz"], 12.5)
        self.assertAlmostEqual(self.d["bw_mhz"], 75 * 256 / 12.5)                        # 1536 MHz
        self.assertAlmostEqual(self.d["range_res_m"], 3e8 / (2 * 1536e6), places=6)      # 0.09766 m
        fc = 60.5e9 + 1536e6 / 2 + (24 / 12.5) * 1e-6 * 75e12                            # 61.412 GHz
        self.assertAlmostEqual(self.d["fc_ghz"] * 1e9, fc, delta=1)
        vres = 3e8 / (2 * 4 * fc * 600e-6)                                               # 4 Doppler bins: 1.0177 m/s
        self.assertAlmostEqual(self.d["vel_res_ms"], vres, places=4)
        self.assertAlmostEqual(self.d["vel_max_ms"], vres * 4 / 2, places=4)             # step x bins / 2
        self.assertAlmostEqual(self.d["burst_idle_us"], 600 - 2 * 4 * (6 + 23))          # accumulation 4: 232 us active, 368 us idle
        self.assertAlmostEqual(self.d["frame_active_us"], 4 * 600)

    def test_ti_advice_triggered_by_the_shipped_profile(self):
        text = " ".join(t for _, t in self.d["msgs"])
        # ADC skip 24 < max(24, 3 us x 12.5 MHz = 37.5), and ramp excess = 23 - 1.92 - 20.48 = 0.6 us = 7.5 samples < 10 (long filter)
        self.assertIn("ADC skip 24", text)
        self.assertIn("7.5 samples", text)
        self.assertFalse([1 for lvl, _ in self.d["msgs"] if lvl == "error"])


class LabOtherDevice(unittest.TestCase):
    def test_1432_port_is_77ghz(self):
        p, problems, d = load("portability/radar-family/cfg/people-count-250ms.iwrl1432.cfg")
        self.assertAlmostEqual(d["fc_ghz"], 77.5 + 0.4096 + 0.2048, places=4)
        self.assertAlmostEqual(d["range_res_m"], 3e8 / (2 * 819.2e6), places=6)
        # lambda/2 at 78.11 GHz is 1.92 mm, not 2.418 mm: asin(lambda / 2d) = asin(3.841/4.836) = 52.6 deg
        self.assertAlmostEqual(d["az_unamb_deg"], 52.6, delta=0.2)
        self.assertTrue(any("aoaFovCfg" in t for _, t in d["msgs"]))

    def test_every_lab_cfg_of_this_chip_parses(self):
        for rel in ("iwrl6432boost/live/cfg/calibrated.cfg", "iwrl6432boost/live/cfg/ceiling-2.7m.cfg", "iwrl6432boost/live/cfg/wall-2m-tilt15.cfg",
                    "iwrl6432boost/live/runs/2026-11-03-walk-v1.cfg", "iwrl6432boost/live/runs/2026-11-03-walk-v2.cfg",
                    "iwrl6432boost/eval/cfg/PresenceDetect-hold12.cfg", "iwrl6432boost/zones/cfg/PresenceDetect-zones.cfg",
                    "portability/radar-family/cfg/people-count-250ms.iwrl6432.cfg", "portability/radar-family/cfg/people-count-250ms.awrl6432.cfg"):
            p, problems, d = load(rel)
            self.assertEqual(problems, [], rel)
            self.assertFalse([t for lvl, t in d["msgs"] if lvl == "error"], rel)


class TIWorkedExamples(unittest.TestCase):
    def test_swra754_chirps_1_to_3(self):
        """SWRA754 sec. 3, 'Decrease the Chirping Time' table. The three chirps differ in sample rate and slope; 32 samples each.
        TI's maximum range (1.5, 3, 1.5 m) is reproduced with IFmax = 0.40 fs, the short-filter visibility in dfp_sensor.h c_DfeFirSel,
        and not with fs/2 (1.875, 3.75, 1.875 m) or 0.45 fs. SWRA754 does not state which filter the table assumes."""
        for fs, slope, bw, res, rng in ((1.25, 50, 1280, 0.117, 1.5), (2.5, 50, 640, 0.234, 3.0), (2.5, 100, 1280, 0.117, 1.5)):
            rate = int(round(100 / fs))
            base = dict(rx_mask=7, tx_mask=3, rate=rate, fir=1, nsamp=32, mimo=4, ramp_us=100.0, idle_us=6.0, skip=63, txstart_us=0.0,
                        slope=slope, fstart=60.0, chirps=2, accum=0, burst_us=200.0, bursts=64, frame_ms=100.0)
            d = calc.derive(base)
            self.assertAlmostEqual(d["bw_mhz"], bw, delta=0.5)
            self.assertAlmostEqual(d["range_res_m"], res, delta=0.0005)    # c/2B: 3e8/(2x1280e6) = 0.1172 -> TI prints 0.117
            self.assertAlmostEqual(d["range_max_m"], rng, delta=0.0005)    # 0.40 x 1.25e6 x 3e8 / (2 x 50e12) = 1.5
            self.assertAlmostEqual(d["range_bin_m"] * d["range_bins"], rng / 0.8, delta=0.001)  # the FFT itself spans fs/2: 1.875 m

    def test_swra754_ramp_end_time_example(self):
        """SWRA754 sec. 3 'Decrease the Chirping Time' example: 256 samples at 5 MHz, ADC start 5 us (25 samples), 10 samples of excess ->
        51.2 + 5 + 2 = 58.2 us (TI then sets 59); B = 30 MHz/us x 51.2 us = 1536 MHz; at 10 MHz with slope 60 and 50 skip samples:
        25.6 + 5 + 1 = 31.6 us (TI sets 32)."""
        p = dict(rx_mask=7, tx_mask=3, rate=20, fir=0, nsamp=256, mimo=4, ramp_us=59.0, idle_us=20.0, skip=25, txstart_us=0.0, slope=30.0,
                 fstart=60.0, chirps=2, accum=0, burst_us=200.0, bursts=64, frame_ms=1000.0)
        d = calc.derive(p)
        self.assertAlmostEqual(d["ramp_min_us"], 58.2, places=6)
        self.assertAlmostEqual(d["bw_mhz"], 1536.0, places=6)
        p.update(rate=10, slope=60.0, skip=50, ramp_us=32.0, idle_us=10.0)
        d = calc.derive(p)
        self.assertAlmostEqual(d["ramp_min_us"], 31.6, places=6)
        self.assertFalse([t for lvl, t in d["msgs"] if lvl == "error"])

    def test_swra754_burst_idle_example(self):
        """SWRA754 sec. 3 technique 2: burst 200 us, idle 6 us, 2 chirps, ramp end 28 us -> interburst idle 132 us."""
        p = dict(rx_mask=7, tx_mask=3, rate=8, fir=0, nsamp=256, mimo=4, ramp_us=28.0, idle_us=6.0, skip=63, txstart_us=0.0, slope=75.0,
                 fstart=60.0, chirps=2, accum=0, burst_us=200.0, bursts=64, frame_ms=1000.0)
        self.assertAlmostEqual(calc.derive(p)["burst_idle_us"], 132.0)

    def test_swra754_angle_rule(self):
        """SWRA754 sec. 3 performance impact: IWRL6432BOOST has 4 channels in azimuth and 2 in elevation; 2/4 rad = 28.6 deg, 2/2 rad = 57 deg."""
        p, _, d = load("iwrl6432boost/live/cfg/people-count-250ms.cfg")
        self.assertAlmostEqual(d["az_res_ti_rule_deg"], 28.65, delta=0.01)
        self.assertAlmostEqual(d["el_res_ti_rule_deg"], 57.3, delta=0.05)

    # SWRA553A Table 1: (name, bandwidth MHz, slope MHz/us, idle us, chirp duration us, resolution m, max range m, max velocity km/h, IF MHz)
    TABLE1 = (
        ("LRR", 300, 10, 8, 30, 0.50, 225, 92.28, 15),
        ("MRR", 540, 12, 10, 45, 0.28, 125, 63.75, 10),
        ("SRR", 750, 15, 12, 50, 0.20, 45, 56.56, 4.5),
        ("USRR", 1500, 30, 50, 50, 0.1, 22.5, 35.3, 4.5),
    )

    def test_swra553a_table1_range(self):
        """SWRA553A Table 1: range resolution c/2B and max range IFmax c/2S for the four example chirps."""
        for name, bw, s, idle, dur, res, rng, vel, ifmax in self.TABLE1:
            self.assertAlmostEqual(calc.range_resolution_m(bw), res, delta=0.005, msg=name)   # TI prints 2 decimals (0.28 for 0.2776)
            self.assertAlmostEqual(calc.max_range_m(ifmax, s), rng, delta=0.01, msg=name)     # 15e6 x 3e8 / (2 x 10e12) = 225

    def test_swra553a_table1_velocity(self):
        """SWRA553A Table 1 max unambiguous velocity = lambda/(4 Tc) at 77 GHz, Tc = chirp duration + inter-chirp duration.
        LRR, MRR and SRR match to the printed 0.01 km/h. USRR does not: 3e8/77e9/(4 x 100 us) = 9.740 m/s = 35.06 km/h, TI prints 35.3.
        The 0.24 km/h (0.7 %) gap is not explained by anything in the document; it is recorded here, not hidden."""
        for name, bw, s, idle, dur, res, rng, vel, ifmax in self.TABLE1:
            kmh = calc.max_velocity_ms(77.0, idle + dur) * 3.6
            if name == "USRR":
                self.assertAlmostEqual(kmh, 35.06, delta=0.01)
                self.assertGreater(abs(kmh - vel), 0.2)           # known unexplained mismatch with TI's printed 35.3
            else:
                self.assertAlmostEqual(kmh, vel, delta=0.02, msg=name)


class Designer(unittest.TestCase):
    def check(self, res, rng, spd, frame, **kw):
        p, d, notes = design.design(res, rng, spd, frame, **kw)
        self.assertLessEqual(d["range_res_m"], res + 1e-9)
        self.assertGreaterEqual(d["range_max_m"], rng)
        self.assertGreaterEqual(d["vel_max_ms"], spd)
        self.assertLessEqual(d["frame_active_us"] + 135.0, frame * 1000)
        self.assertEqual([t for lvl, t in d["msgs"] if lvl in ("error", "warn")], [])
        # the printed lines parse back to the same numbers
        lines = cfg.parse_text("\n".join(design.cfg_lines(p)))
        p2, problems, _ = calc.params_from_lines(lines)
        self.assertEqual(problems, [])
        d2 = calc.derive(p2)
        self.assertAlmostEqual(d2["range_res_m"], d["range_res_m"], places=6)
        self.assertAlmostEqual(d2["vel_max_ms"], d["vel_max_ms"], places=6)
        return p, d, notes

    def test_brief_example(self):
        self.check(0.1, 6, 3, 100)

    def test_coarser_long_range(self):
        self.check(0.25, 12, 2, 250)

    def test_velocity_resolution_target(self):
        p, d, notes = self.check(0.15, 8, 2.5, 200, vel_res=0.1)
        self.assertLessEqual(d["vel_res_ms"], 0.1)

    def test_77ghz_device(self):
        p, d, _ = self.check(0.2, 8, 3, 100, device="1432")
        self.assertGreaterEqual(p["fstart"], 76.0)

    def test_impossible_is_refused(self):
        with self.assertRaises(design.DesignError):
            design.design(0.01, 6, 3, 100)       # 1 cm needs 15 GHz of sweep; the band is 7 GHz
        with self.assertRaises(design.DesignError):
            design.design(0.1, 60, 3, 100)       # 60 m at 10 cm resolution needs an IF no standard rate gives


class Checks(unittest.TestCase):
    base = dict(rx_mask=7, tx_mask=3, rate=15, fir=0, nsamp=128, mimo=4, ramp_us=28.0, idle_us=6.0, skip=32, txstart_us=0.0, slope=40.0,
                fstart=60.5, chirps=2, accum=0, burst_us=200.0, bursts=64, frame_ms=250.0)

    def msgs(self, **kw):
        p = dict(self.base)
        p.update(kw)
        return [(l, t) for l, t in calc.derive(p)["msgs"]]

    def test_clean(self):
        self.assertEqual(self.msgs(), [])

    def test_adc_outside_ramp(self):
        m = self.msgs(ramp_us=20.0)   # ADC window 4.8 + 19.2 = 24 us > 20 us
        self.assertTrue(any(l == "error" and "outside the ramp" in t for l, t in m))

    def test_frame_shorter_than_chirps(self):
        m = self.msgs(frame_ms=10.0)  # 64 x 200 us = 12.8 ms
        self.assertTrue(any(l == "error" and "frame period" in t for l, t in m))
        m = self.msgs(burst_us=50.0)  # 2 x 34 us = 68 us
        self.assertTrue(any(l == "error" and "burst period" in t for l, t in m))

    def test_sweep_out_of_band(self):
        m = self.msgs(fstart=63.5)    # 63.5 + 40 x 28 us = 64.62 GHz
        self.assertTrue(any(l == "error" and "band" in t for l, t in m))

    def test_field_out_of_range_reported(self):
        lines = cfg.parse_text("chirpComnCfg 120 0 0 128 4 28 0\nchirpTimingCfg 6 70 0 40 60.5")
        probs = []
        for ln in lines:
            probs += cfg.decode(ln)[1]
        self.assertEqual(len(probs), 2)   # decimator 120 > 100, skip 70 > 63

    def test_comments_and_cases(self):
        lines = cfg.parse_text("% a comment\nchannelCfg 7 3 0 % trailing\n\n")
        self.assertEqual([(l.cmd, l.args) for l in lines], [("channelCfg", ["7", "3", "0"])])


class CLI(unittest.TestCase):
    def test_explain_and_design_run(self):
        import io
        from contextlib import redirect_stdout
        from chirptool import cli
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = cli.main(["explain", os.path.join(REPO, "iwrl6432boost/live/cfg/people-count-250ms.cfg")])
        self.assertEqual(rc, 0)
        self.assertIn("range resolution              0.1831 m", buf.getvalue())
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = cli.main(["design", "--range-res", "0.1", "--max-range", "6", "--max-speed", "3", "--frame-ms", "100"])
        self.assertEqual(rc, 0)
        self.assertIn("frameCfg 2 0", buf.getvalue())


if __name__ == "__main__":
    unittest.main()
