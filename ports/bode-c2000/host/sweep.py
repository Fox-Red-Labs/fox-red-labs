"""Measure the frequency response of the loop running on the chip, draw the Bode plot, check it against the exact curve.

  python3 sweep.py <serial port> <out prefix> [--points 40] [--amp 2000]

Writes <prefix>.csv, <prefix>.png and <prefix>-summary.txt. Exit code 0 when every point is inside the error bounds.
"""
import argparse
import sys
import time
import numpy as np
import chip
import model

BOUND_DB, BOUND_DEG = 0.10, 1.0
BOUND_FC, BOUND_PM, BOUND_GM = 0.02, 1.0, 0.3     # fraction, degrees, dB


def ang_diff(meas, exact):
    return np.degrees(np.angle(meas / exact))


def run(port, prefix, points=40, amp=2000):
    c = chip.Chip(port)
    info = c.info()
    ms = np.unique(np.round(np.logspace(1, np.log10(5000), points) / 10).astype(int))
    f = ms * 10.0
    P = np.zeros(len(ms), complex); T = np.zeros(len(ms), complex)
    t0 = time.monotonic()
    for i, m in enumerate(ms):
        xd, xc, xy = c.point(int(m), amp)
        P[i] = xy / xd           # plant: y over the injected-plus-compensator input d
        T[i] = -xc / xd          # open loop: the compensator output c is -T times d when the loop is closed
    sweep_s = time.monotonic() - t0
    c.close()
    Pe, Te = model.plant_z(f), model.loop_z(f)
    out = []
    err = {}
    for name, M, E in (("plant", P, Pe), ("loop", T, Te)):
        gdb = 20 * np.log10(np.abs(M) / np.abs(E)); pdeg = ang_diff(M, E)
        err[name] = (gdb, pdeg)
        out.append("%s: max |gain error| %.4f dB at %.0f Hz, max |phase error| %.3f deg at %.0f Hz"
                   % (name, np.max(np.abs(gdb)), f[np.argmax(np.abs(gdb))], np.max(np.abs(pdeg)), f[np.argmax(np.abs(pdeg))]))
    fine = np.logspace(1, np.log10(9000), 6000)
    ex = model.margins(fine, model.loop_z(fine))
    ex_pts = model.margins(f, Te)
    me = model.margins(f, T)
    def fmt(m):
        return "crossover %.1f Hz, phase margin %.2f deg, gain margin %.2f dB at %.0f Hz" % (m[0], m[1], m[3], m[2])
    out += ["points: %d from %.0f Hz to %.0f Hz (%.2f decades), sweep time %.2f s, injection %.3f of duty" % (len(f), f[0], f[-1], np.log10(f[-1] / f[0]), sweep_s, amp * 1e-5),
            "exact (dense grid):    " + fmt(ex), "exact (same points):    " + fmt(ex_pts), "measured:              " + fmt(me)]
    ok = all(np.max(np.abs(e[0])) <= BOUND_DB and np.max(np.abs(e[1])) <= BOUND_DEG for e in err.values())
    mok = (abs(me[0] / ex[0] - 1) <= BOUND_FC and abs(me[1] - ex[1]) <= BOUND_PM and abs(me[3] - ex[3]) <= BOUND_GM)
    out.append("margins vs dense exact: crossover %+.2f %%, phase margin %+.2f deg, gain margin %+.2f dB" % ((me[0] / ex[0] - 1) * 100, me[1] - ex[1], me[3] - ex[3]))
    out.append("bounds: %.2f dB, %.1f deg per point; crossover %d %%, phase margin %.1f deg, gain margin %.1f dB" % (BOUND_DB, BOUND_DEG, BOUND_FC * 100, BOUND_PM, BOUND_GM))
    # the check must be able to fail: the same measurement against models with one part value changed by 2 percent
    for label, attr, scale, M, fn in (("inductor L +2 %", "L", 1.02, P, model.plant_z), ("compensator Kp +2 %", "KP", 1.02, T, model.loop_z)):
        old = getattr(model, attr); setattr(model, attr, old * scale)
        E2 = fn(f); setattr(model, attr, old)
        out.append("sensitivity, exact curve with %s: max |gain error| %.3f dB, max |phase error| %.2f deg" % (label, np.max(np.abs(20 * np.log10(np.abs(M) / np.abs(E2)))), np.max(np.abs(ang_diff(M, E2)))))
    out.append("RESULT: %s (points %s, margins %s)" % ("PASS" if ok and mok else "FAIL", "ok" if ok else "out", "ok" if mok else "out"))
    open(prefix + "-summary.txt", "w").write("\n".join(out) + "\n")
    print("\n".join(out))
    with open(prefix + ".csv", "w") as fh:
        fh.write("f_hz,plant_gain_db,plant_phase_deg,plant_exact_gain_db,plant_exact_phase_deg,loop_gain_db,loop_phase_deg,loop_exact_gain_db,loop_exact_phase_deg,plant_gain_err_db,plant_phase_err_deg,loop_gain_err_db,loop_phase_err_deg\n")
        for i in range(len(f)):
            fh.write("%.0f,%.4f,%.3f,%.4f,%.3f,%.4f,%.3f,%.4f,%.3f,%.4f,%.3f,%.4f,%.3f\n" % (
                f[i], 20 * np.log10(abs(P[i])), np.degrees(np.angle(P[i])), 20 * np.log10(abs(Pe[i])), np.degrees(np.angle(Pe[i])),
                20 * np.log10(abs(T[i])), np.degrees(np.angle(T[i])), 20 * np.log10(abs(Te[i])), np.degrees(np.angle(Te[i])),
                err["plant"][0][i], err["plant"][1][i], err["loop"][0][i], err["loop"][1][i]))
    plot(prefix + ".png", f, P, T, fine, ex, me)
    return 0 if ok and mok else 1


def plot(path, f, P, T, fine, ex, me):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    fig, ax = plt.subplots(2, 2, figsize=(11, 7), sharex=True)
    for col, (name, M, Efun) in enumerate((("Plant, duty to output voltage", P, model.plant_z), ("Open loop (compensator x plant)", T, model.loop_z))):
        Ef = Efun(fine)
        ax[0][col].semilogx(fine, 20 * np.log10(np.abs(Ef)), "-", color="#888", lw=1.5, label="exact (computed on the Mac)")
        ax[0][col].semilogx(f, 20 * np.log10(np.abs(M)), "o", color="#c8102e", ms=4, label="measured on the chip")
        ph_e = np.degrees(np.unwrap(np.angle(Ef))); ph_m = np.degrees(np.unwrap(np.angle(M)))
        ph_m += 360 * np.round((ph_e[np.argmin(np.abs(fine - f[0]))] - ph_m[0]) / 360)
        ax[1][col].semilogx(fine, ph_e, "-", color="#888", lw=1.5)
        ax[1][col].semilogx(f, ph_m, "o", color="#c8102e", ms=4)
        ax[0][col].set_title(name); ax[0][col].set_ylabel("gain (dB)"); ax[1][col].set_ylabel("phase (deg)"); ax[1][col].set_xlabel("frequency (Hz)")
        for r in (0, 1):
            ax[r][col].grid(True, which="both", alpha=0.3)
    ax[0][1].axhline(0, color="#444", lw=0.8)
    ax[1][1].axhline(-180, color="#444", lw=0.8)
    ax[0][1].axvline(me[0], color="#1b6ca8", ls="--", lw=1)
    ax[1][1].axvline(me[0], color="#1b6ca8", ls="--", lw=1)
    ax[0][0].legend(loc="lower left", fontsize=8)
    fig.suptitle("Measured Bode plot, F2800137 running a simulated buck at 20 kHz: crossover %.0f Hz, phase margin %.1f deg, gain margin %.1f dB (exact %.0f Hz, %.1f deg, %.1f dB)"
                 % (me[0], me[1], me[3], ex[0], ex[1], ex[3]), fontsize=9)
    fig.tight_layout(); fig.savefig(path, dpi=110)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("port"); ap.add_argument("prefix"); ap.add_argument("--points", type=int, default=40); ap.add_argument("--amp", type=int, default=2000)
    a = ap.parse_args()
    sys.exit(run(a.port, a.prefix, a.points, a.amp))
