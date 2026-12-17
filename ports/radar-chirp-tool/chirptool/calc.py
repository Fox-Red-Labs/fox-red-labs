# SPDX-License-Identifier: BSD-3-Clause
"""The arithmetic: from chirp and frame fields to range, velocity, timing, duty and angle numbers, plus the checks.

Every formula carries its source tag (see cfg.SOURCES). C is 3e8 m/s, the value TI's demo and TI's notes use (S3 dpc.c
MMWDEMO_RFPARSER_SPEED_OF_LIGHT_IN_METERS_PER_SEC; T2 eq. 9 note).
"""
import math

from . import cfg

C = 3.0e8
STANDARD_RATES = (100, 80, 60, 50, 40, 25, 20, 15, 13, 10, 8)  # S1 ValidDigSampRates: TI validated spur performance only for these
BANDS = {"60": (57.0, 64.0), "77": (76.0, 81.0)}  # S2 h_ChirpRampEndTime doc: "60G Devices: 57 - 64GHz, 77G Devices: 76 - 81 GHz"


def pow2roundup(n):
    """Smallest power of two >= n (S3 mathUtils_pow2roundup)."""
    p = 1
    while p < n:
        p *= 2
    return p


def popcount(x):
    return bin(int(x)).count("1")


def range_resolution_m(bw_mhz):
    """Range resolution = c / (2 B)  [T1 eq.3; T2 eq.9]."""
    return C / (2.0 * bw_mhz * 1e6)


def max_range_m(if_max_mhz, slope_mhz_us):
    """Max range = IFmax c / (2 S)  [T1 eq.1]."""
    return if_max_mhz * 1e6 * C / (2.0 * slope_mhz_us * 1e12)


def max_velocity_ms(fc_ghz, tc_us):
    """Max unambiguous velocity = lambda / (4 Tc), Tc the time between samples of one Doppler series  [T1 eq.4]."""
    return (C / (fc_ghz * 1e9)) / (4.0 * tc_us * 1e-6)


def derive(p):
    """p: dict of field values (see PARAM_KEYS). Returns dict d of derived numbers, d['msgs'] = [(level, text)]."""
    d = {"msgs": []}
    msg = lambda lvl, t: d["msgs"].append((lvl, t))

    rate, n, fir = p["rate"], p["nsamp"], p["fir"]
    ramp, idle, skip, txs = p["ramp_us"], p["idle_us"], p["skip"], p["txstart_us"]
    slope, f0 = p["slope"], p["fstart"]
    chirps, accum, burst, bursts = p["chirps"], p["accum"], p["burst_us"], p["bursts"]
    frame_ms = p["frame_ms"]
    acc = max(accum, 1)

    # ADC sample rate = 100 MHz / digOutputSampRate  [S2 c_DigOutputSampRate: APLL/(rate*4) with a 400 MHz APLL; T2 eq. 10]
    fs = 100.0 / rate
    d["fs_mhz"] = fs
    # time the ADC collects samples = samples / rate  [T2 eq. 13]
    t_samp = n / fs
    d["t_samp_us"] = t_samp
    # ADC start delay after the ramp knee = skip samples / sample rate  [S1 mmw_cli.c adcStartTime = skip * (1/fs); T2 eq. 11]
    adc_start = skip / fs
    d["adc_start_us"] = adc_start
    # sampled sweep bandwidth B = slope x sampling time  [T2 eq. 8; S3 dpc.c: bandwidth = slope*N/fs]
    bw = slope * t_samp
    d["bw_mhz"] = bw
    d["ramp_sweep_mhz"] = slope * ramp
    d["f_start_sample_ghz"] = f0 + slope * adc_start / 1e3
    d["f_stop_sample_ghz"] = d["f_start_sample_ghz"] + bw / 1e3
    d["f_stop_ramp_ghz"] = f0 + slope * ramp / 1e3
    # centre frequency used for wavelength = start + B/2 + adcStart x slope  [S3 dpc.c centerFreq]
    fc = f0 + (bw / 2.0 + adc_start * slope) / 1e3
    d["fc_ghz"] = fc
    lam = C / (fc * 1e9)
    d["lambda_mm"] = lam * 1e3

    # range resolution = c / (2 B)  [T1 eq. 3; T2 eq. 9]
    d["range_res_m"] = range_resolution_m(bw) if bw else float("inf")
    # range bin size = c fs / (2 S pow2(N))  [S3 dpc.c rangeStep]; equals the resolution when N is a power of two
    npow = pow2roundup(n)
    d["range_bins"] = npow // 2  # real-only sampling: half the FFT points  [S1 numRangeBins = pow2roundup(N)/2]
    d["range_bin_m"] = C * fs * 1e6 / (2.0 * slope * 1e12 * npow) if slope else float("inf")
    d["range_bins_span_m"] = d["range_bins"] * d["range_bin_m"]
    # max range from the IF the filter passes: R = IFmax c / (2 S)  [T1 eq. 1], IFmax = 0.45 fs (long FIR) or 0.40 fs (short FIR)
    # [S2 c_DfeFirSel: "0 to 0.45 x Sampling Rate", "0 to 0.40 x Sampling Rate"]
    frac = 0.45 if fir == 0 else 0.40
    d["if_max_mhz"] = frac * fs
    d["range_max_m"] = max_range_m(frac * fs, slope) if slope else float("inf")

    # chirp cycle = idle + ramp end time  [S2 w_BurstPeriodicity: BURST_ACTIVE = N x ACCUM x (CHIRP_IDLE + CHIRP_RAMP_END)]
    cycle = idle + ramp
    d["chirp_cycle_us"] = cycle
    burst_active = chirps * acc * cycle
    d["burst_active_us"] = burst_active
    # interburst idle = burst period - chirps x (idle + ramp)  [T2 eq. 4; example 200 - 2 x (6+28) = 132 us]
    d["burst_idle_us"] = burst - burst_active
    # frame active = bursts x burst period; frame idle = frame period - active  [S2 w_FramePeriodicity]
    frame_active = bursts * burst
    d["frame_us"] = frame_ms * 1000.0
    d["frame_active_us"] = frame_active
    d["frame_idle_us"] = d["frame_us"] - frame_active
    d["duty_active"] = frame_active / d["frame_us"] if frame_ms else float("nan")
    d["rf_on_us"] = bursts * chirps * acc * ramp
    d["duty_ramp"] = d["rf_on_us"] / d["frame_us"] if frame_ms else float("nan")
    d["adc_on_us"] = bursts * chirps * acc * t_samp
    d["duty_adc"] = d["adc_on_us"] / d["frame_us"] if frame_ms else float("nan")

    ntx, nrx = popcount(p["tx_mask"]), popcount(p["rx_mask"])
    d["ntx"], d["nrx"], d["nvirt"] = ntx, nrx, ntx * nrx  # S3 dpc.c numVirtualAntennas = numTx x numRx

    # Doppler layout and velocity numbers  [S3 dpc.c, doaStaticCfg numDopplerChirps and dopplerStep]
    mode = None
    if ntx > 1 and bursts > 1 and chirps == 2:
        mode = "burst"
        ndop = bursts
    elif ntx > 1 and bursts == 1:
        mode = "single burst"
        ndop = chirps // ntx
    elif ntx <= 1 and bursts == 1:
        mode = "single burst, 1 TX"
        ndop = chirps
    else:
        ndop = None
        msg("error", "frame layout not accepted by the demo: 2 TX needs (bursts > 1 and exactly 2 chirps per burst) or 1 burst; "
                     "1 TX needs 1 burst [S3 dpc.c returns DPU_DOAPROC_EINVAL]")
    d["doppler_mode"] = mode
    if ndop:
        nbins_d = pow2roundup(ndop)
        d["doppler_chirps"], d["doppler_bins"] = ndop, nbins_d
        if mode == "burst":
            # step = c / (2 x bins x fc x burst period)  [S3 dpc.c dopplerStep, burst branch]
            vstep = C / (2.0 * nbins_d * fc * 1e9 * burst * 1e-6)
        else:
            # step = c / (2 x chirps x fc x chirp cycle) / accum  [S3 dpc.c dopplerStep, normal branch]
            vstep = C / (2.0 * chirps * fc * 1e9 * cycle * 1e-6)
            if accum:
                vstep /= accum
        d["vel_res_ms"] = vstep
        # max unambiguous velocity = step x bins / 2  [S3 dpc.c dopplerUnit; equals lambda / (4 Tc) of T1 eq. 4 with Tc = sampling period]
        d["vel_max_ms"] = vstep * nbins_d / 2.0
        d["doppler_period_us"] = burst if mode == "burst" else cycle * ntx
    else:
        d["vel_res_ms"] = d["vel_max_ms"] = None

    # antenna geometry
    ants = p.get("ants")
    if ants:
        ants = ants[: ntx * nrx] if ntx * nrx else ants
        cols = [a[1] for a in ants]
        rows = [a[0] for a in ants]
        ncol, nrow = max(cols) - min(cols) + 1, max(rows) - min(rows) + 1  # S3 dpc.c numAntCol / numAntRow
        d["ant_assumed"] = False
    else:
        ncol, nrow = d["nvirt"], 1
        d["ant_assumed"] = True
    d["ant_cols"], d["ant_rows"] = ncol, nrow
    dx = p.get("distx_mm") or 0.0
    dz = p.get("distz_mm") or 0.0
    # d = 0 means half a wavelength  [S3 dpc.c lambdaOverDistX = 2.0 when the distance is 0]
    dxm = dx * 1e-3 if dx else lam / 2
    dzm = dz * 1e-3 if dz else lam / 2
    d["ant_dx_mm"], d["ant_dz_mm"] = dxm * 1e3, dzm * 1e3
    # angular resolution = lambda / (d N cos(theta)) radians  [T1 eq. 7/8 (written in degrees); T2 sec. 3: 2/N rad for d = lambda/2]
    d["az_res_deg"] = math.degrees(lam / (dxm * ncol)) if ncol else None
    d["el_res_deg"] = math.degrees(lam / (dzm * nrow)) if nrow and not d["ant_assumed"] else None
    d["az_res_ti_rule_deg"] = math.degrees(2.0 / ncol) if ncol else None  # T2: "2 / N radians"
    d["el_res_ti_rule_deg"] = math.degrees(2.0 / nrow) if nrow and not d["ant_assumed"] else None
    # unambiguous angle = asin(lambda / (2 d))  [T1 eq. 6]
    d["az_unamb_deg"] = math.degrees(math.asin(min(1.0, lam / (2 * dxm))))
    d["el_unamb_deg"] = math.degrees(math.asin(min(1.0, lam / (2 * dzm)))) if not d["ant_assumed"] else None

    _checks(p, d, msg)
    return d


def _checks(p, d, msg):
    rate, n, fir = p["rate"], p["nsamp"], p["fir"]
    fs, ramp, idle, skip = d["fs_mhz"], p["ramp_us"], p["idle_us"], p["skip"]
    # ADC window must sit inside the ramp: ramp >= ADC start + sampling time (+ ramp excess)  [T2 eq. 7, Fig. 3-1]
    excess_samples = 10 if fir == 0 else 7  # T2 step 3: >= 10 samples (long FIR), >= 7 (short FIR)
    d["ramp_min_us"] = d["adc_start_us"] + d["t_samp_us"] + excess_samples / fs
    d["ramp_excess_us"] = ramp - d["adc_start_us"] - d["t_samp_us"]
    if d["ramp_excess_us"] < 0:
        msg("error", "ADC samples fall outside the ramp: ADC start %.2f us + sampling %.2f us = %.2f us, but the ramp ends at %.2f us [T2 eq. 7]"
            % (d["adc_start_us"], d["t_samp_us"], d["adc_start_us"] + d["t_samp_us"], ramp))
    elif d["ramp_excess_us"] < excess_samples / fs - 1e-9:
        msg("warn", "ramp ends only %.2f us (%.1f samples) after the last ADC sample; TI asks for at least %d samples (%.2f us) with the %s filter [T2 sec. 3, step 3]"
            % (d["ramp_excess_us"], d["ramp_excess_us"] * fs, excess_samples, excess_samples / fs, "long" if fir == 0 else "short"))
    rec_skip = max(24, 3.0 * fs)
    if skip < rec_skip - 1e-9:
        msg("warn", "ADC skip %d samples (%.2f us) is under TI's recommended minimum max(24, 3 us x fs) = %.1f samples; shorter delays may give a less linear ramp [T2 sec. 3 note; S2 h_ChirpAdcStartTime]"
            % (skip, d["adc_start_us"], rec_skip))
    if rate not in STANDARD_RATES:
        msg("warn", "decimator %d (%.3f MHz) is not one of TI's validated sample rates %s; the demo prints 'non-standard ADC sampling rates are not validated for spur performance' [S1 CLI_MMWaveChirpCommonCfg]"
            % (rate, fs, list(STANDARD_RATES)))
    # sweep inside the band  [S2 h_ChirpRampEndTime]
    band = BANDS["77"] if p["fstart"] >= 70 else BANDS["60"]
    top = d["f_stop_ramp_ghz"]
    if not (band[0] <= p["fstart"] and max(top, p["fstart"]) <= band[1]):
        msg("error", "ramp sweeps %.3f to %.3f GHz, outside the %.0f to %.0f GHz band of this part [S2 h_ChirpRampEndTime]" % (p["fstart"], top, band[0], band[1]))
    # idle times  [T2 sec. 1 idle-state table]
    imin = max((6.0 if p.get("low_power") else 4.0) - p["txstart_us"], 3.1)
    d["interchirp_idle_min_us"] = imin
    if idle < imin - 1e-9:
        msg("warn", "chirp idle %.2f us is under the documented minimum %.2f us (%s) [T2 sec. 1]" % (idle, imin, "low-power modes on" if p.get("low_power") else "low-power modes off"))
    if abs(p["txstart_us"]) > 3.0:
        msg("warn", "TX start %.2f us is outside the recommended +-3 us [S2 xh_ChirpTxStartTime]" % p["txstart_us"])
    if d["burst_idle_us"] < 0:
        msg("error", "burst period %.1f us is shorter than its %d x %d chirps (%.1f us active) [S2 w_BurstPeriodicity]"
            % (p["burst_us"], p["chirps"], max(p["accum"], 1), d["burst_active_us"]))
    elif p["bursts"] > 1 and d["burst_idle_us"] < 95.0 - 1e-9:
        msg("warn", "interburst idle %.1f us is under the documented 95 us minimum [T2 sec. 1]" % d["burst_idle_us"])
    if p["frame_ms"] and d["frame_idle_us"] < 0:
        msg("error", "frame period %.3f ms is shorter than its %d bursts x %.1f us = %.3f ms [S2 w_FramePeriodicity]"
            % (p["frame_ms"], p["bursts"], p["burst_us"], d["frame_active_us"] / 1e3))
    elif p["frame_ms"] and d["frame_idle_us"] < 135.0 - 1e-9:
        msg("warn", "interframe idle %.1f us is under the documented 135 us minimum [T2 sec. 1]" % d["frame_idle_us"])
    if p["accum"] == 1:
        msg("error", "chirpsAccum 1 is not valid: use 0 (off) or 2 to 64 [S2 c_NumOfChirpsAccum]")
    # TX pattern vs TX count  [S2 c_ChirpTxMimoPatSel]
    if d["ntx"] == 2 and p["mimo"] == 0:
        msg("warn", "both TX on with TX pattern 0: the TX signals are not separated, so the virtual array is not formed [S2 c_ChirpTxMimoPatSel]")
    if d["ntx"] == 1 and p["mimo"] in (1, 4):
        msg("warn", "TX pattern %d needs 2 TX but only 1 is enabled in channelCfg [S2 c_ChirpTxMimoPatSel]" % p["mimo"])
    if n & (n - 1):
        msg("note", "%d samples is not a power of two: the range FFT pads to %d points, so the range bin (%.4f m) is smaller than the resolution (%.4f m) [S3 dpc.c rangeStep]"
            % (n, pow2roundup(n), d["range_bin_m"], d["range_res_m"]))
    rs = p.get("range_sel")
    if rs and rs[1] > d["range_max_m"] + 1e-9:
        msg("warn", "rangeSelCfg reports up to %.2f m but the IF filter only passes %.2f m of range [T1 eq. 1; S2 c_DfeFirSel]" % (rs[1], d["range_max_m"]))
    if rs and rs[1] > d["range_bins_span_m"] + 1e-9:
        msg("warn", "rangeSelCfg reports up to %.2f m but the range FFT spans %.2f m [S3 dpc.c]" % (rs[1], d["range_bins_span_m"]))
    fov = p.get("fov")
    if fov and d.get("az_unamb_deg") and max(abs(fov[0]), abs(fov[1])) > d["az_unamb_deg"] + 1e-9:
        msg("warn", "aoaFovCfg azimuth +-%d deg is wider than the unambiguous +-%.0f deg of this antenna spacing [T1 eq. 6]" % (max(abs(fov[0]), abs(fov[1])), d["az_unamb_deg"]))
    tr = p.get("tracking7")
    if tr and d.get("vel_max_ms"):
        vmax_cfg, vres_cfg, dt_cfg = tr[0] / 10.0, tr[1] / 1000.0, tr[2]
        d["tracking_check"] = (vmax_cfg, vres_cfg, dt_cfg)
        if abs(vmax_cfg - d["vel_max_ms"]) > 0.06:
            msg("warn", "trackingCfg max radial velocity %.2f m/s differs from the chirp's %.2f m/s [L1; S3]" % (vmax_cfg, d["vel_max_ms"]))
        if abs(vres_cfg - d["vel_res_ms"]) > 0.005:
            msg("warn", "trackingCfg velocity resolution %.3f m/s differs from the chirp's %.3f m/s [L1; S3]" % (vres_cfg, d["vel_res_ms"]))
        if p["frame_ms"] and abs(dt_cfg - p["frame_ms"]) > 0.5:
            msg("warn", "trackingCfg deltaT %g ms differs from frameCfg period %g ms [L1]" % (dt_cfg, p["frame_ms"]))


def params_from_lines(lines):
    """Build the derive() parameter dict from parsed cfg.Line objects (last occurrence of a command wins, as in the demo).
    Returns (params or None, problems list, decoded {cmd: pairs})."""
    problems, decoded = [], {}
    last = {}
    for ln in lines:
        last[ln.cmd] = ln
    for cmd, ln in last.items():
        pairs, probs = cfg.decode(ln)
        problems += probs
        if pairs is not None:
            decoded[cmd] = pairs
    need = ("chirpComnCfg", "chirpTimingCfg", "frameCfg")
    missing = [c for c in need if c not in decoded or len(decoded[c]) < len(cfg.FIELDS[c])]
    if "channelCfg" not in decoded:
        missing.append("channelCfg")
    if missing:
        return None, problems + ["missing or incomplete command(s): " + ", ".join(sorted(set(missing)))], decoded
    g = lambda cmd: {f.name: v for f, v in decoded[cmd]}
    ch, cc, ct, fr = g("channelCfg"), g("chirpComnCfg"), g("chirpTimingCfg"), g("frameCfg")
    p = dict(
        rx_mask=ch["rxChannelEn"], tx_mask=ch["txChannelEn"],
        rate=cc["digOutputSampRate"], fir=cc["dfeFirSel"], nsamp=cc["numAdcSamples"], mimo=cc["chirpTxMimoPatSel"],
        ramp_us=cc["rampEndTime"], idle_us=ct["chirpIdleTime"], skip=ct["adcSkipSamples"], txstart_us=ct["txStartTime"],
        slope=ct["freqSlope"], fstart=ct["startFreq"], chirps=fr["chirpsPerBurst"], accum=fr["chirpsAccum"],
        burst_us=fr["burstPeriod"], bursts=fr["burstsPerFrame"], frame_ms=fr["framePeriod"],
        low_power=(g("lowPowerCfg")["lowPowerMode"] == 1) if "lowPowerCfg" in decoded else False,
    )
    if "rangeSelCfg" in decoded:
        r = g("rangeSelCfg")
        p["range_sel"] = (r["minRange"], r["maxRange"])
    if "aoaFovCfg" in decoded:
        a = g("aoaFovCfg")
        p["fov"] = (a["minAzimuth"], a["maxAzimuth"], a["minElevation"], a["maxElevation"])
    ag = last.get("antGeometryCfg")
    if ag is not None:
        vals = [cfg._num(t) for t in ag.args]
        if len(vals) in (12, 13, 14) and None not in vals:  # 6 row/col pairs + optional X and Z spacing in mm  [S1 CLI_MmwDemo_AntGeometryCfg]
            p["ants"] = [(int(vals[2 * i]), int(vals[2 * i + 1])) for i in range(6)]
            p["distx_mm"] = vals[12] if len(vals) > 12 else 0.0
            p["distz_mm"] = vals[13] if len(vals) > 13 else 0.0
        else:
            problems.append("line %d: antGeometryCfg takes 12 row/col values then up to 2 spacings in mm, this has %d [S1 CLI_MmwDemo_AntGeometryCfg]" % (ag.no, len(vals)))
    tc = last.get("trackingCfg")
    if tc is not None and len(tc.args) >= 7:  # 05.04 form: enable paramSet numPoints numTracks maxVel(x0.1 m/s) velRes(mm/s) deltaT(ms)  [L1]
        v = [cfg._num(t) for t in tc.args[4:7]]
        if None not in v:
            p["tracking7"] = tuple(v)
    return p, problems, decoded
