#!/usr/bin/env python3
"""Will this cfg start? Two memory limits of TI's presence and tracking demo, worked out before the radar sees it.

  cfg_fit.py <file.cfg> [more.cfg ...]      exit 0 when every file fits, 1 when one does not
  cfg_fit.py --selftest

A `sensorStart` that fails leaves the demo's command line dead until the board is reset, so a cfg that does not
fit costs a trip to the reset button. Both checks are the demo's own sums (MMWAVE-L-SDK 05.05.04.02):

  -30207  the DOA step's working sets must fit the hardware accelerator's 16 kB memory banks
          (source/datapath/dpu/doaproc/v0/doaproc.c, DPU_DoaProc_config)
  -40102  the radar cube, detection matrix and index matrices must fit the demo's L3 RAM, 377,856 bytes
          (examples/mmw_demo/motion_and_presence_detection/source/dpc/dpc.c and motion_detect.h)

The L3 sum here counts the radar cubes, detection matrices, range profiles and index matrices; the demo allocates
other buffers too, so a cfg within 10 percent of the limit is reported as "close", not as fitting. Checked against three starts on an IWRL6432BOOST (two failed
with these codes, one ran, 2026-11-14) and TI's own tracking cfg. The 1432 parts use the same sources and header.
"""
import sys

BANK = 0x4000                                   # CSL_APP_HWA_BANK_SIZE
L3 = 0x40000 + 160 * 1024 - 39 * 1024           # L3_MEM_SIZE
CLOSE = 0.90


def pow2(n):
    p = 1
    while p < n:
        p *= 2
    return p


def read(path):
    cfg = {}
    for raw in open(path):
        t = raw.split()
        if t and not t[0].startswith("%"):
            cfg[t[0]] = t[1:]
    return cfg


def fit(cfg):
    """Returns (problems, notes). problems is a list of (code, text); empty means it should start."""
    need = [k for k in ("channelCfg", "chirpComnCfg", "frameCfg", "sigProcChainCfg") if k not in cfg]
    if need:
        return [("cfg", "missing " + ", ".join(need))], []
    tx = bin(int(cfg["channelCfg"][1])).count("1"); rx = bin(int(cfg["channelCfg"][0])).count("1")
    samples = int(cfg["chirpComnCfg"][3]); bins = pow2(samples) // 2
    chirps, bursts = int(cfg["frameCfg"][0]), int(cfg["frameCfg"][3])
    s = cfg["sigProcChainCfg"]
    az, el, mode = int(s[0]), int(s[1]), int(s[2])
    order = int(s[8]) if len(s) > 8 else 0
    major, minor = mode in (1, 3), mode in (2, 3)
    problems, notes = [], []
    if tx > 1 and major:
        if bursts > 1 and chirps == 2:
            dop = bursts
        elif bursts == 1:
            dop = chirps // tx
        else:
            return [("cfg", "with two transmitters the demo takes bursts > 1 with 2 chirps a burst, or 1 burst (dpc.c)")], []
    else:
        dop = bursts * chirps // max(tx, 1)
    dop_minor = int(s[4]) * int(s[5]) if minor else 0
    two_d = el > 1                               # elevation used: 32-bit complex out of the azimuth FFT
    for name, d in (("major", dop if major else 0), ("minor", dop_minor)):
        if not d:
            continue
        db = pow2(d)
        if db > 256:
            problems.append(("-30213", f"{name} motion: {db} Doppler bins, the limit is 256"))
        if tx * rx * d * 4 > BANK:
            problems.append(("-30207", f"{name} motion: one range bin of the radar cube is {tx * rx * d * 4} B, a bank is {BANK} B"))
        if 2 * d * az * (8 if two_d else 4) > 2 * BANK:
            problems.append(("-30207", f"{name} motion: azimuth FFT output {2 * d * az * (8 if two_d else 4)} B, two banks are {2 * BANK} B "
                             f"(Doppler chirps x azimuth size must stay at or under {2 * BANK // (2 * (8 if two_d else 4))})"))
        if order == 0 and az * el * db * 4 > 2 * BANK:
            problems.append(("-30207", f"{name} motion: Doppler-then-elevation order needs {az * el * db * 4} B, two banks are {2 * BANK} B; "
                             "use elevation-then-Doppler (last value of sigProcChainCfg = 1) or smaller sizes"))
        if order == 1 and az * db * 8 > 2 * BANK:
            problems.append(("-30207", f"{name} motion: elevation output {az * db * 8} B, two banks are {2 * BANK} B"))
    # L3: a radar cube, a detection matrix and a range profile for each motion mode; one pair of index matrices
    coherent = int(s[3]) in (1, 2)
    total = 0
    for d in (dop if major else 0, dop_minor):
        if d:
            total += bins * tx * rx * 4 * d + bins * az * 4 + bins * 4
    db = pow2(dop if major else dop_minor)
    if order == 0:
        total += (bins * az * (el if two_d else 1) if coherent else 0) + (bins * az if two_d else 0)
    else:
        total += (bins * az if coherent else 0) + (bins * az * db if two_d else 0)
    notes.append(f"{bins} range bins, {dop if major else dop_minor} Doppler chirps, {az} x {el} angle grid; "
                 f"L3 use about {total:,} of {L3:,} B ({100 * total // L3} percent)")
    if total > L3:                                # the demo allocates before it configures the DOA step, so this one shows first
        problems.insert(0, ("-40102", f"radar cube and matrices need about {total:,} B, L3 RAM is {L3:,} B: fewer ADC samples, chirps or a smaller angle grid"))
    elif total > CLOSE * L3:
        notes.append("close to the L3 limit: the demo's smaller buffers are not counted here, so this may still fail with -40102")
    return problems, notes


def selftest():
    base = dict(channelCfg="7 3 0".split())
    def c(samples, frame, sig):
        return dict(base, chirpComnCfg=f"8 0 0 {samples} 4 23 2".split(), frameCfg=frame.split(), sigProcChainCfg=sig.split())
    codes = lambda cfg: [p[0] for p in fit(cfg)[0]]
    # the three starts on the IWRL6432BOOST, 2026-11-14, one burst of 128 chirps
    assert codes(c(256, "128 0 5000 1 100 0", "64 32 1 2 0 0 0 0.6 1"))[0] == "-40102"         # failed -40102
    assert codes(c(256, "128 0 5000 1 100 0", "32 16 1 2 0 0 0 0.6 0")) == ["-30207"]          # failed -30207
    assert codes(c(128, "128 0 5000 1 100 0", "32 16 1 2 0 0 0 0.6 1")) == []                  # ran, 10 frames a second
    # TI's TrackingClassification_MidBw.cfg: 16 bursts of 2 chirps, major and minor motion
    assert codes(c(256, "2 8 600 16 200 0", "64 32 3 2 4 4 0 0.6 1")) == []
    assert codes(c(128, "4 0 5000 3 100 0", "32 16 1 2 0 0 0 0.6 1")) == ["cfg"]
    assert codes(dict(base)) == ["cfg"]
    print("selftest ok: three starts on the board and TI's tracking cfg")


def main():
    if len(sys.argv) < 2:
        print(__doc__); return 2
    if sys.argv[1] == "--selftest":
        selftest(); return 0
    bad = 0
    for path in sys.argv[1:]:
        problems, notes = fit(read(path))
        if problems and problems[0][0] == "cfg" and problems[0][1].startswith("missing channelCfg, chirpComnCfg, frameCfg"):
            print("skipped  " + path + "  (no chirp lines: not a chirp cfg)"); continue
        print(("DOES NOT FIT  " if problems else "fits  ") + path)
        for code, text in problems:
            print(f"  {code}: {text}")
        for n in notes:
            print("  " + n)
        bad |= bool(problems)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
