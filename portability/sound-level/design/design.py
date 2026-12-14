#!/usr/bin/env python3
"""Design the noise-sensor filter chain and write core/ns_coefs.h.

Chain (target: 48 kHz output, decimation 48, PDM clock 2.304 MHz):
  PDM 2.304 MHz -> CIC order 4, R=24 (as a 96-tap byte-table FIR) -> 96 kHz
                -> 33-tap FIR, decimate by 2, corrects the CIC droop and the
                   bilinear error of the A-weighting filter -> 48 kHz
                -> A-weighting, 3 biquads (bilinear transform of the analog
                   prototype, poles 20.6, 107.7, 737.9, 12194 Hz: IEC 61672-1
                   annex, recalled, not quoted) -> mean square -> dB.

numpy only. Run: python3 design/design.py  (writes core/ns_coefs.h, design/response.json)
"""
import json
import math
import os
import numpy as np

FS_PDM = 2_304_000
R1 = 24
CIC_N = 4
FS1 = FS_PDM // R1          # 96 kHz
FS = FS1 // 2               # 48 kHz
FIR_TAPS = 33
F1, F2, F3, F4 = 20.598997, 107.65265, 737.86223, 12194.217

HERE = os.path.dirname(os.path.abspath(__file__))


def a_analog_db(f):
    f = np.asarray(f, dtype=float)
    f2 = f * f
    num = (F4 ** 2) * f2 * f2
    den = (f2 + F1 ** 2) * np.sqrt((f2 + F2 ** 2) * (f2 + F3 ** 2)) * (f2 + F4 ** 2)
    a1k = (F4 ** 2) * 1e12 / ((1e6 + F1 ** 2) * math.sqrt((1e6 + F2 ** 2) * (1e6 + F3 ** 2)) * (1e6 + F4 ** 2))
    return 20 * np.log10(num / den / a1k)


def cic_taps():
    h = np.ones(1)
    for _ in range(CIC_N):
        h = np.convolve(h, np.ones(R1))
    return h.astype(np.int64)            # length 93, sum 24**4


def freq_resp(h, f, fs):
    n = np.arange(len(h))
    return np.array([np.sum(h * np.exp(-2j * np.pi * fi / fs * n)) for fi in np.atleast_1d(f)])


def a_sos():
    """Bilinear transform, three sections, each as (b0,b1,b2,a1,a2), a0 = 1."""
    def zp(fp):
        p = -2 * math.pi * fp
        return (2 * FS + p) / (2 * FS - p)
    p1, p2, p3, p4 = zp(F1), zp(F2), zp(F3), zp(F4)
    sos = [
        [1.0, -2.0, 1.0, -2 * p1, p1 * p1],          # two zeros at z=1, double pole 20.6 Hz
        [1.0, -2.0, 1.0, -(p2 + p3), p2 * p3],        # two zeros at z=1, poles 107.7 and 737.9 Hz
        [1.0, 2.0, 1.0, -2 * p4, p4 * p4],            # two zeros at z=-1, double pole 12194 Hz
    ]
    # scale each section to unity peak gain (fixed-point headroom), then fix 1 kHz to 0 dB in section 3
    f = np.geomspace(5, FS / 2 * 0.999, 4000)
    for s in sos:
        g = np.max(np.abs(sos_resp([s], f)))
        s[0] /= g; s[1] /= g; s[2] /= g
    g1k = abs(sos_resp(sos, [1000.0])[0])
    return sos, 1.0 / g1k


def a_first_order():
    """The same bilinear filter as six real first-order sections with 16-bit coefficients:
    four high-pass  y = x - x1 + y1 - k*y1   (k = 1 - pole, as k_q / 2**shift)
    two low-pass    y = g*(x + x1) + p*y1    (double pole at 12194 Hz, Q16)."""
    def zp(fp):
        p = -2 * math.pi * fp
        return (2 * FS + p) / (2 * FS - p)
    hp = []
    for fp, sh in ((F1, 24), (F1, 24), (F2, 22), (F3, 19)):
        hp.append((int(round((1 - zp(fp)) * (1 << sh))), sh))
    p4 = zp(F4)
    lp = (int(round((1 - p4) / 2 * 65536)), int(round(p4 * 65536)))
    z = np.exp(2j * np.pi * 1000.0 / FS)
    h = 1.0
    for kq, sh in hp:
        h *= (1 - 1 / z) / (1 - (1 - kq / (1 << sh)) / z)
    for _ in range(2):
        h *= (lp[0] / 65536) * (1 + 1 / z) / (1 - (lp[1] / 65536) / z)
    return hp, lp, 1.0 / abs(h)


def sos_resp(sos, f):
    z = np.exp(2j * np.pi * np.asarray(f, dtype=float) / FS)
    h = np.ones(len(z), dtype=complex)
    for b0, b1, b2, a1, a2 in sos:
        h *= (b0 + b1 / z + b2 / z ** 2) / (1 + a1 / z + a2 / z ** 2)
    return h


def design_fir(sos, gain):
    """Least-squares linear-phase FIR at 96 kHz: passband target undoes the CIC droop and the
    bilinear A-weighting error up to 16 kHz, tapers to 20 kHz; stopband 28 to 48 kHz."""
    hc = cic_taps() / float(R1 ** CIC_N)
    fp = np.linspace(10, 20000, 400)
    fs_ = np.linspace(28000, 48000, 300)
    droop = np.abs(freq_resp(hc, fp, FS_PDM))
    a_err = 10 ** (a_analog_db(fp) / 20) / (np.abs(sos_resp(sos, fp)) * gain)
    a_err = np.minimum(a_err, 10 ** (6 / 20))                  # cap the boost at 6 dB
    want_p = a_err / droop
    w_p = np.where(fp <= 16000, 1.0, 0.15)
    f_all = np.concatenate([fp, fs_])
    want = np.concatenate([want_p, np.zeros(len(fs_))])
    w = np.concatenate([w_p, np.full(len(fs_), 3.0)])
    m = (FIR_TAPS - 1) // 2
    k = np.arange(1, m + 1)
    # zero-phase amplitude: h[m] + 2 * sum h[m+k] cos(2 pi f k / fs)
    amat = np.hstack([np.ones((len(f_all), 1)), 2 * np.cos(2 * np.pi * np.outer(f_all, k) / FS1)])
    sol, *_ = np.linalg.lstsq(amat * w[:, None], want * w, rcond=None)
    return np.concatenate([sol[:0:-1], sol])


IEC_CLASS1 = [  # nominal Hz, upper dB, lower dB. IEC 61672-1:2013 table 3, class 1, recalled (not bought, not quoted).
    (20, 2.0, -2.0), (25, 2.0, -1.5), (31.5, 1.5, -1.5), (40, 1.0, -1.0), (50, 1.0, -1.0), (63, 1.0, -1.0),
    (80, 1.0, -1.0), (100, 1.0, -1.0), (125, 1.0, -1.0), (160, 1.0, -1.0), (200, 1.0, -1.0), (250, 1.0, -1.0),
    (315, 1.0, -1.0), (400, 1.0, -1.0), (500, 1.0, -1.0), (630, 1.0, -1.0), (800, 1.0, -1.0), (1000, 0.7, -0.7),
    (1250, 1.0, -1.0), (1600, 1.0, -1.0), (2000, 1.0, -1.0), (2500, 1.0, -1.0), (3150, 1.0, -1.0),
    (4000, 1.0, -1.0), (5000, 1.5, -1.5), (6300, 1.5, -2.0), (8000, 1.5, -2.5), (10000, 2.0, -3.0),
    (12500, 2.0, -5.0), (16000, 2.5, -16.0), (20000, 3.0, -99.0),
]


def main():
    sos, gain = a_sos()
    fir = design_fir(sos, gain)
    hc = cic_taps()

    # designed end-to-end response (CIC * FIR * A) against the analog A curve
    rows = []
    for fn, up, lo in IEC_CLASS1:
        f = 1000.0 * 10 ** (round(10 * math.log10(fn / 1000.0)) / 10)       # exact third-octave centre
        g = (abs(freq_resp(hc / float(R1 ** CIC_N), f, FS_PDM)[0]) * abs(freq_resp(fir, f, FS1)[0])
             * abs(sos_resp(sos, [f])[0]) * gain)
        err = 20 * math.log10(g) - float(a_analog_db(f))
        rows.append({"f_nominal": fn, "f_exact": round(f, 2), "a_target_db": round(float(a_analog_db(f)), 3),
                     "design_error_db": round(err, 3), "class1_upper": up, "class1_lower": lo,
                     "inside_class1": bool(lo <= err <= up)})
    fstop = np.linspace(28000, 48000, 200)
    stop_db = float(np.max(20 * np.log10(np.abs(freq_resp(fir, fstop, FS1)) + 1e-12)))
    # CIC alias rejection: worst gain in the bands that fold onto 0 to 20 kHz at 96 kHz
    worst = -999.0
    for kk in range(1, R1 // 2 + 1):
        fb = np.linspace(kk * FS1 - 20000, min(kk * FS1 + 20000, FS_PDM / 2), 80)
        worst = max(worst, float(np.max(20 * np.log10(np.abs(freq_resp(hc / float(R1 ** CIC_N), fb, FS_PDM)) + 1e-12))))
    out = {"fs_pdm": FS_PDM, "fs_out": FS, "cic": {"order": CIC_N, "R": R1, "worst_alias_gain_db": round(worst, 1)},
           "fir": {"taps": FIR_TAPS, "stopband_max_db": round(stop_db, 1)}, "a_weight_vs_class1": rows,
           "all_inside_class1": all(r["inside_class1"] for r in rows)}
    with open(os.path.join(HERE, "response.json"), "w") as fh:
        json.dump(out, fh, indent=1)

    # ---- header
    q14 = np.round(fir * (1 << 14)).astype(int)
    lines = ["/* Generated by design/design.py. Do not edit. */", "#ifndef NS_COEFS_H", "#define NS_COEFS_H",
             "#include <stdint.h>", f"#define NS_FS_PDM {FS_PDM}", f"#define NS_FS_OUT {FS}",
             f"#define NS_CIC_R {R1}", f"#define NS_CIC_GAIN {R1 ** CIC_N}", f"#define NS_CIC_TAPS 96",
             f"#define NS_FIR_TAPS {FIR_TAPS}", ""]
    hc96 = np.concatenate([hc, np.zeros(3, dtype=np.int64)])
    lines.append("static const int16_t ns_cic_taps[96] = {" + ",".join(str(int(v)) for v in hc96) + "};")
    lines.append("static const float ns_fir_f[NS_FIR_TAPS] = {" + ",".join(f"{v:.9e}f" for v in fir) + "};")
    lines.append("static const int16_t ns_fir_q14[NS_FIR_TAPS] = {" + ",".join(str(int(v)) for v in q14) + "};")
    lines.append("/* b0,b1,b2,a1,a2 per section */")
    lines.append("static const float ns_sos_f[3][5] = {" + ",".join(
        "{" + ",".join(f"{v:.9e}f" for v in s) + "}" for s in sos) + "};")
    lines.append("static const double ns_sos_d[3][5] = {" + ",".join(
        "{" + ",".join(f"{v:.17e}" for v in s) + "}" for s in sos) + "};")
    lines.append("static const int32_t ns_sos_q30[3][5] = {" + ",".join(
        "{" + ",".join(str(int(round(v * (1 << 30)))) for v in s) + "}" for s in sos) + "};")
    hp, lp, g1 = a_first_order()
    lines.append("/* first-order form: high-pass k (k/2^shift = 1 - pole), low-pass g and p in Q16 */")
    lines.append("static const uint16_t ns_hp_k[4] = {" + ",".join(str(k) for k, _ in hp) + "};")
    lines.append("static const uint8_t ns_hp_shift[4] = {" + ",".join(str(sh) for _, sh in hp) + "};")
    lines.append(f"#define NS_LP_G {lp[0]}")
    lines.append(f"#define NS_LP_P {lp[1]}")
    lines.append(f"#define NS_A1_GAIN_DB {20 * math.log10(g1):.6f}f")
    lines.append(f"#define NS_A_GAIN {gain:.9e}f")
    lines.append(f"#define NS_A_GAIN_DB {20 * math.log10(gain):.6f}f")
    lines += ["#endif", ""]
    os.makedirs(os.path.join(HERE, "..", "core"), exist_ok=True)
    with open(os.path.join(HERE, "..", "core", "ns_coefs.h"), "w") as fh:
        fh.write("\n".join(lines))

    print(f"CIC{CIC_N} R={R1}: worst alias gain {worst:.1f} dB; FIR {FIR_TAPS} taps stopband {stop_db:.1f} dB; "
          f"max |cic tap| {int(hc.max())}; fir sum|h| {np.abs(fir).sum():.3f}; A gain {gain:.4f}")
    bad = [r for r in rows if not r["inside_class1"]]
    print("design error vs analog A, dB:", " ".join(f"{r['f_nominal']}:{r['design_error_db']:+.2f}" for r in rows))
    print("outside class 1:", [r["f_nominal"] for r in bad] or "none")


if __name__ == "__main__":
    main()
