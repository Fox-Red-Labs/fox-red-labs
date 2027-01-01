#!/usr/bin/env python3
"""Host check of the DSP core, float and fixed builds.

Expectation first: a sine of amplitude a (re full scale) at f reads
    20*log10(a) + A(f) + 120 dB(A)        (A(f): analog A-weighting, design.py)
Checks:
  1. frequency sweep at -20 dBFS, error against the expectation and the class 1 limits (recalled);
  2. level sweep at 1 kHz from -6 to -80 dBFS (linearity and the floor of each build);
  3. call size: 3, 9, 288 and 3000 byte calls give the same level;
  4. known bad case: the same 1 kHz tone must NOT read the same as a 100 Hz tone (A(100) = -19.1 dB),
     so a chain with the weighting bypassed cannot pass.
Writes test/host_results.json. Exit 1 on a failed check.
"""
import json
import math
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "design"))
import design  # noqa: E402

BUILD = os.path.join(HERE, "build")


def build(variant):
    os.makedirs(BUILD, exist_ok=True)
    exe = os.path.join(BUILD, f"ns_host_{variant.lower()}")
    subprocess.run(["cc", "-O2", "-Wall", "-Wextra", f"-DNS_{variant}", "-I", os.path.join(ROOT, "core"),
                    os.path.join(ROOT, "core", "ns.c"), os.path.join(ROOT, "core", "ns_pcm.c"), os.path.join(HERE, "ns_host.c"), "-lm", "-o", exe], check=True)
    return exe


def tone(exe, f, amp, secs=1.5, chunk=288, pcm=None):
    out = subprocess.run([exe, "tone", str(f), str(amp), str(secs)], check=True, capture_output=True, text=True,
                         env=dict(os.environ, NS_CHUNK=str(chunk), **({"NS_PCM": str(pcm)} if pcm is not None else {}))).stdout
    return float(out.split()[0])


def main():
    res = {"variants": {}}
    ok = True
    for variant in ("FLOAT", "FIXED"):
        exe = build(variant)
        sweep = []
        for fn, up, lo in design.IEC_CLASS1:
            f = 1000.0 * 10 ** (round(10 * math.log10(fn / 1000.0)) / 10)
            want = 20 * math.log10(0.1) + float(design.a_analog_db(f)) + 120.0
            got = tone(exe, f, 0.1, 2.5 if f < 100 else 1.5)
            err = got - want
            inside = lo - 0.1 <= err <= up + 0.1
            sweep.append({"f": fn, "expected_db": round(want, 2), "measured_db": got, "error_db": round(err, 2),
                          "inside_class1": inside})
            ok &= inside
        levels = []
        for dbfs in (-6, -20, -40, -60, -70, -80):
            got = tone(exe, 1000.0, 10 ** (dbfs / 20))
            levels.append({"dbfs": dbfs, "expected_db": dbfs + 120.0, "measured_db": got,
                           "error_db": round(got - (dbfs + 120.0), 2)})
        # linear within 0.3 dB down to -60 dBFS (60 dB SPL at the default calibration)
        ok &= all(abs(r["error_db"]) <= 0.3 for r in levels if r["dbfs"] >= -60)
        d = tone(exe, 1000.0, 0.1) - tone(exe, 100.0, 0.1, 2.5)
        bad_case = abs(d - 19.1) < 0.5
        ok &= bad_case
        # the result must not depend on how the stream is cut into calls: 3, 9, 288 and 3000 bytes
        chunks = {c: tone(exe, 1000.0, 0.1, 1.5, c) for c in (3, 9, 288, 3000)}
        chunk_ok = len(set(chunks.values())) == 1
        ok &= chunk_ok
        # the PCM entry, fed the first stage's samples, gives the PDM entry's level exactly; at half the gain it reads 6.0 dB less
        pdm_db, pcm_db, half_db = tone(exe, 1000.0, 0.1), tone(exe, 1000.0, 0.1, pcm=1), tone(exe, 1000.0, 0.1, pcm=0.5)
        pcm_ok = pdm_db == pcm_db and abs((pdm_db - half_db) - 6.02) < 0.15
        ok &= pcm_ok
        print(f"{variant}: PCM entry {pcm_db} against PDM {pdm_db} dB, half gain {half_db}: {'PASS' if pcm_ok else 'FAIL'}")
        res["variants"][variant.lower()] = {"chunk_sizes_agree": chunk_ok, "chunk_levels": chunks, "pcm_entry": {"pdm_db": pdm_db, "pcm_db": pcm_db, "half_gain_db": half_db, "same": pcm_ok},"sweep_minus20dbfs": sweep, "level_sweep_1khz": levels,
                                            "a100_minus_a1k_db": round(-d, 2), "weighting_present": bad_case}
        worst = max(sweep, key=lambda r: abs(r["error_db"]) if r["f"] <= 12500 else 0)
        print(f"{variant}: worst error to 12.5 kHz {worst['error_db']:+.2f} dB at {worst['f']} Hz; "
              f"16 kHz {sweep[-2]['error_db']:+.2f}, 20 kHz {sweep[-1]['error_db']:+.2f}; "
              f"level errors {[r['error_db'] for r in levels]}; A(100)-A(1k) {-d:.2f}")
    res["pass"] = bool(ok)
    res["note"] = ("Test source is a 2nd-order sigma-delta modulator, noise floor near -79 dBFS in band; "
                   "a real microphone is 4th order. Low-level errors below -60 dBFS include the source's own noise.")
    with open(os.path.join(HERE, "host_results.json"), "w") as fh:
        json.dump(res, fh, indent=1)
    print("PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
