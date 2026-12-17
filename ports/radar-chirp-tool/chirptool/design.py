# SPDX-License-Identifier: BSD-3-Clause
"""Propose chirp and frame field values for range, speed and frame-time targets, inside the documented limits.

The search is plain enumeration (sample rate x filter x samples), so every proposal can be re-derived by hand with calc.derive().
Choices that follow a documented rule carry its source tag (see cfg.SOURCES).
"""
import math

from . import calc

C = calc.C


class DesignError(Exception):
    pass


def design(range_res, max_range, max_speed, frame_ms, vel_res=None, device="6432", fstart=None, tx_mask=3, rx_mask=7, idle_us=6.0):
    ntx, nrx = calc.popcount(tx_mask), calc.popcount(rx_mask)
    if device == "1432":
        band, f0 = calc.BANDS["77"], 77.5 if fstart is None else fstart
    else:
        band, f0 = calc.BANDS["60"], 60.5 if fstart is None else fstart
    if not (band[0] <= f0 <= band[1]):
        raise DesignError("start frequency %.3f GHz is outside the %.0f to %.0f GHz band [S2 h_ChirpRampEndTime]" % (f0, band[0], band[1]))
    b_req = C / (2.0 * range_res) / 1e6  # MHz; range resolution = c / 2B  [T1 eq.3]
    room = (band[1] - f0) * 1e3  # MHz left above the start frequency
    best = None
    for rate in calc.STANDARD_RATES:  # only rates TI validated  [S1 ValidDigSampRates]
        fs = 100.0 / rate
        for fir in (0, 1):
            frac = 0.45 if fir == 0 else 0.40  # [S2 c_DfeFirSel]
            for n in (16, 32, 64, 128, 256, 512, 1024):  # powers of two so bin size = resolution  [S3 rangeStep]
                s = math.ceil(b_req * fs / n * 100.0) / 100.0  # smallest slope (0.01 MHz/us steps) giving B >= B_req  [T2 eq.8]
                if s > 399.0 or s <= 0:  # [S2 xh_ChirpRfFreqSlope +-13972 LSB]
                    continue
                if frac * fs * 1e6 * C / (2.0 * s * 1e12) < max_range:  # max range = IFmax c / 2S  [T1 eq.1]
                    continue
                skip = math.ceil(max(24.0, 3.0 * fs))  # [T2 sec.3 note]
                if skip > 63:
                    continue
                excess = 10 if fir == 0 else 7  # [T2 sec.3 step 3]
                ramp = math.ceil((skip + n + excess) / fs * 10.0) / 10.0  # ramp = ADC start + sampling + excess  [T2 eq.7]
                if s * ramp > room:
                    continue
                key = (ramp, n)
                if best is None or key < best[0]:
                    best = (key, dict(rate=rate, fir=fir, nsamp=n, slope=s, skip=skip, ramp_us=ramp, fs=fs))
    if best is None:
        raise DesignError("no chirp meets range resolution %.3f m and max range %.2f m with a standard sample rate, slope <= 399 MHz/us and a sweep inside the band; "
                          "relax one of them (finer resolution needs more bandwidth, longer range needs a slower slope)" % (range_res, max_range))
    b = best[1]
    bw = b["slope"] * b["nsamp"] / b["fs"]
    fc = f0 + (bw / 2.0 + b["skip"] / b["fs"] * b["slope"]) / 1e3
    lam_c = C / (fc * 1e9)  # c / fc
    cycle = idle_us + b["ramp_us"]
    notes = []
    # velocity: unambiguous speed = c / (4 fc Tb)  [T1 eq.4 with Tb the Doppler sampling period; S3 dopplerUnit]
    tb_max = lam_c / (4.0 * max_speed) * 1e6  # us
    tb_min = ntx * cycle + 95.0  # chirps in a burst + 95 us interburst idle  [T2 sec.1]
    if ntx > 1 and tb_max >= tb_min:
        mode = "burst"
        tb = math.floor(tb_max * 10.0) / 10.0
        want = 32
        if vel_res:
            want = calc.pow2roundup(int(math.ceil(lam_c / (2.0 * vel_res * tb * 1e-6))))  # step = c/(2 N fc Tb)  [S3]
        n_b = max(want, 8)
        while n_b > 2 and n_b * tb + 135.0 > frame_ms * 1e3:  # leave the 135 us interframe idle  [T2 sec.1]
            n_b //= 2
        if n_b * tb + 135.0 > frame_ms * 1e3:
            raise DesignError("frame of %.1f ms cannot hold even 2 bursts of %.1f us" % (frame_ms, tb))
        if vel_res and n_b < want:
            notes.append("frame time limits the Doppler bursts to %d; the %.3f m/s velocity resolution target needs %d" % (n_b, vel_res, want))
        frame_fields = dict(chirps=2, accum=0, burst_us=tb, bursts=n_b)
    else:
        mode = "single burst"
        cyc_max = lam_c / (4.0 * ntx * max_speed) * 1e6 if ntx else 0
        if cycle > cyc_max:
            raise DesignError("max speed %.2f m/s needs a chirp cycle of at most %.1f us with %d TX; this chirp's cycle is %.1f us (ramp %.1f us + idle %.1f us). "
                              "Lower the speed target or accept a coarser range or shorter range" % (max_speed, cyc_max, ntx, cycle, b["ramp_us"], idle_us))
        want = 32
        if vel_res:
            want = calc.pow2roundup(int(math.ceil(lam_c / (2.0 * vel_res * ntx * cycle * 1e-6))))
        n_d = max(want, 8)
        while n_d > 2 and n_d * ntx * cycle + 135.0 > frame_ms * 1e3:
            n_d //= 2
        if vel_res and n_d < want:
            notes.append("frame time limits the Doppler chirps to %d; the %.3f m/s velocity resolution target needs %d" % (n_d, vel_res, want))
        chirps = n_d * ntx
        frame_fields = dict(chirps=chirps, accum=0, burst_us=math.ceil(chirps * cycle * 10.0) / 10.0, bursts=1)
    p = dict(rx_mask=rx_mask, tx_mask=tx_mask, rate=b["rate"], fir=b["fir"], nsamp=b["nsamp"], mimo=4 if ntx > 1 else 0,
             ramp_us=b["ramp_us"], idle_us=idle_us, skip=b["skip"], txstart_us=0.0, slope=b["slope"], fstart=f0,
             frame_ms=frame_ms, low_power=True, **frame_fields)
    d = calc.derive(p)
    d["design_mode"] = mode
    errs = [t for lvl, t in d["msgs"] if lvl == "error"]
    if errs:
        raise DesignError("internal check failed: " + "; ".join(errs))
    return p, d, notes


def cfg_lines(p):
    """The four command lines that carry the design, in the demo's own argument order [S1]."""
    f = lambda x: ("%g" % round(x, 4))
    return [
        "channelCfg %d %d 0" % (p["rx_mask"], p["tx_mask"]),
        "chirpComnCfg %d 0 %d %d %d %s 0" % (p["rate"], p["fir"], p["nsamp"], p["mimo"], f(p["ramp_us"])),
        "chirpTimingCfg %s %d %s %s %s" % (f(p["idle_us"]), p["skip"], f(p["txstart_us"]), f(p["slope"]), f(p["fstart"])),
        "frameCfg %d %d %s %d %s 0" % (p["chirps"], p["accum"], f(p["burst_us"]), p["bursts"], f(p["frame_ms"])),
    ]
