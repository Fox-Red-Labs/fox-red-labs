# SPDX-License-Identifier: BSD-3-Clause
"""Plain-words rendering of a parsed configuration and its derived numbers."""
from . import calc, cfg


def _fmt(v):
    return ("%g" % v) if isinstance(v, float) else str(v)


def _meaning(f, v):
    """Extra words for coded fields."""
    n = f.name
    if n == "rxChannelEn":
        return "%d receivers" % calc.popcount(v)
    if n == "txChannelEn":
        return "%d transmitters" % calc.popcount(v)
    if n == "digOutputSampRate":
        return "ADC sample rate %.4g MHz" % (100.0 / v)
    if n == "dfeFirSel":
        return "long filter" if v == 0 else "short filter"
    if n == "chirpTxMimoPatSel":
        return {0: "TX pattern off", 1: "TDM, 2 TX take turns", 4: "BPM, 2 TX with phase coding"}.get(v, "not accepted")
    if n == "rxHpfSel":
        return {0: "175 kHz", 1: "350 kHz", 2: "700 kHz", 3: "1400 kHz"}.get(v, "")
    if n == "lowPowerMode":
        return "sleeps between chirps" if v == 1 else "no sleep between chirps"
    if n == "adcSkipSamples":
        return ""
    if n == "chirpsAccum":
        return "no accumulation" if v == 0 else ""
    if n == "numFrames":
        return "runs until stopped" if v == 0 else ""
    return ""


def _ants(args):
    v = args[:12]
    pairs = ["(%s,%s)" % (v[i], v[i + 1]) for i in range(0, len(v) - 1, 2)]
    return " ".join(pairs) + "  spacing " + " / ".join(args[12:14]) + " mm"


def render_fields(lines):
    out = []
    problems = []
    for ln in lines:
        pairs, probs = cfg.decode(ln)
        problems += probs
        if pairs is None and ln.cmd == "antGeometryCfg":
            out.append(ln.text)
            out.append("    6 virtual antennas as (row, col) pairs, then X and Z spacing in mm: %s   [S1 CLI_MmwDemo_AntGeometryCfg]" % _ants(ln.args))
            continue
        if pairs is None and ln.cmd == "trackingCfg":
            out.append(ln.text)
            if len(ln.args) >= 7:
                out.append("    05.04 form: enable, paramSet, numPoints, numTracks, max radial velocity %s (x0.1 m/s), velocity resolution %s (mm/s), deltaT %s ms; checked against the chirp below   [L1]" % tuple(ln.args[4:7]))
            else:
                out.append("    05.05 form: enable, paramSet, numPoints, numTracks[, boresight]; the demo computes velocity and deltaT from the chirp and frame   [L1]")
            continue
        if pairs is None:
            if ln.cmd in cfg.KNOWN_NOT_INTERPRETED:
                out.append("%s    (not interpreted by this tool)" % ln.text)
            else:
                out.append("%s    (unknown command to this tool)" % ln.text)
            continue
        out.append(ln.text)
        for f, v in pairs:
            extra = _meaning(f, v)
            out.append("    %-31s %-10s %-8s %s%s" % (f.name, _fmt(v), f.unit, f.meaning, ("  -> " + extra) if extra else ""))
    return out, problems


def render_derived(d):
    L = []
    a = L.append
    a("Chirp")
    a("  ADC sample rate               %.4g MHz        [S2 c_DigOutputSampRate, T2 eq.10]" % d["fs_mhz"])
    a("  ADC start delay               %.3f us         (skip samples / rate)  [S1, T2 eq.11]" % d["adc_start_us"])
    a("  ADC sampling time             %.3f us         (samples / rate)  [T2 eq.13]" % d["t_samp_us"])
    a("  whole ramp sweeps             %.1f MHz, %.4f to %.4f GHz   [S2 h_ChirpRampEndTime band]" % (d["ramp_sweep_mhz"], d["f_stop_ramp_ghz"] - d["ramp_sweep_mhz"] / 1e3, d["f_stop_ramp_ghz"]))
    a("  swept bandwidth actually sampled  %.1f MHz, %.4f to %.4f GHz   (slope x sampling time)  [T2 eq.8, S3]" % (d["bw_mhz"], d["f_start_sample_ghz"], d["f_stop_sample_ghz"]))
    a("  centre frequency / wavelength %.4f GHz / %.3f mm   [S3 centerFreq]" % (d["fc_ghz"], d["lambda_mm"]))
    a("Range")
    a("  range resolution              %.4f m          (c / 2B)  [T1 eq.3, T2 eq.9]" % d["range_res_m"])
    a("  range bin                     %.4f m, %d bins, spans %.2f m   [S3 rangeStep, S1 numRangeBins]" % (d["range_bin_m"], d["range_bins"], d["range_bins_span_m"]))
    a("  max range the IF filter passes %.2f m         (IF %.3f MHz = %s filter)  [T1 eq.1, S2 c_DfeFirSel]" % (d["range_max_m"], d["if_max_mhz"], "0.45 fs long" if abs(d["if_max_mhz"] - 0.45 * d["fs_mhz"]) < 1e-9 else "0.40 fs short"))
    a("Velocity")
    if d["vel_res_ms"] is None:
        a("  not computed: the frame layout is not accepted (see errors)")
    else:
        a("  layout                        %s mode, %d Doppler chirps -> %d Doppler bins   [S3 dpc.c]" % (d["doppler_mode"], d["doppler_chirps"], d["doppler_bins"]))
        a("  velocity resolution           %.4f m/s       [S3 dopplerStep, T1 eq.5]" % d["vel_res_ms"])
        a("  max unambiguous velocity      +-%.3f m/s      [S3 dopplerUnit, T1 eq.4]" % d["vel_max_ms"])
    a("Timing")
    a("  chirp cycle (idle + ramp)     %.2f us" % d["chirp_cycle_us"])
    a("  burst active / idle           %.2f us / %.2f us   (interburst idle = period - chirps x cycle)  [T2 eq.4]" % (d["burst_active_us"], d["burst_idle_us"]))
    a("  frame active / idle           %.3f ms / %.3f ms of %.3f ms   [S2 w_FramePeriodicity]" % (d["frame_active_us"] / 1e3, d["frame_idle_us"] / 1e3, d["frame_us"] / 1e3))
    a("  duty cycle                    frame active %.2f %%, ramps on %.2f %%, ADC sampling %.2f %%" % (100 * d["duty_active"], 100 * d["duty_ramp"], 100 * d["duty_adc"]))
    a("Antennas")
    a("  virtual antennas              %d TX x %d RX = %d   [S3 numVirtualAntennas]" % (d["ntx"], d["nrx"], d["nvirt"]))
    if d["ant_assumed"]:
        a("  array                         no antGeometryCfg in the file: assumed %d virtual antennas in one line at half a wavelength (%.3f mm); elevation not computed" % (d["nvirt"], d["ant_dx_mm"]))
        a("  angle resolution at boresight azimuth %.1f deg (TI's 2/N rule: %.1f)   [T1 eq.7-8, T2 sec.3]" % (d["az_res_deg"], d["az_res_ti_rule_deg"]))
        a("  unambiguous angle             +-%.0f deg azimuth   [T1 eq.6]" % d["az_unamb_deg"])
    else:
        a("  array                         %d columns x %d rows, spacing %.3f / %.3f mm (X / Z)" % (d["ant_cols"], d["ant_rows"], d["ant_dx_mm"], d["ant_dz_mm"]))
        a("  angle resolution at boresight azimuth %.1f deg (TI's 2/N rule: %.1f), elevation %.1f deg (%.1f)   [T1 eq.7-8, T2 sec.3]" % (d["az_res_deg"], d["az_res_ti_rule_deg"], d["el_res_deg"], d["el_res_ti_rule_deg"]))
        a("  unambiguous angle             +-%.0f deg azimuth, +-%.0f deg elevation   [T1 eq.6]" % (d["az_unamb_deg"], d["el_unamb_deg"]))
    return L


def render_messages(d, problems):
    L = []
    order = {"error": 0, "warn": 1, "note": 2}
    for lvl, t in sorted(d["msgs"], key=lambda m: order[m[0]]):
        L.append("%-5s %s" % (lvl.upper(), t))
    for t in problems:
        L.append("%-5s %s" % ("FIELD", t))
    return L


def legend(used=("S1", "S2", "S3", "T1", "T2", "L1")):
    return ["  %s  %s" % (k, cfg.SOURCES[k]) for k in used]


def explain_params(p, problems=()):
    d = calc.derive(p)
    out = render_derived(d)
    msgs = render_messages(d, list(problems))
    return d, out, msgs
