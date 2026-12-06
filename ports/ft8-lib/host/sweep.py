"""Mac-only sweep: how many of upstream's expected messages in a band the reduced configuration decodes. Prints one line per configuration."""
import glob, subprocess, sys, pathlib, tempfile
import ft8common as C

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parents[2]
WAV = REPO / "third-party/ft8_lib/test/wav"
scratch = pathlib.Path(sys.argv[1])
configs = [  # rate, fmin, fmax, tosr, fosr
    (4000, 800, 1850, 2, 2), (4000, 800, 1850, 2, 1), (4000, 800, 1850, 1, 2), (4000, 600, 1900, 2, 1), (12000, 200, 3000, 2, 2)]
# the full upstream test set is needed: git archive of the pinned commit into a scratch folder, path in argv[2]
if len(sys.argv) > 2:
    WAV = pathlib.Path(sys.argv[2])
files = sorted(glob.glob(str(WAV / "*.txt")) + glob.glob(str(WAV / "20m_busy/*.txt")))
for rate, fmin, fmax, to, fo in configs:
    exe = scratch / f"ref_{rate}_{fmin}_{fmax}_{to}{fo}"
    subprocess.run([str(HERE / "build_ref.sh"), str(exe), f"-DFT8R_RATE={rate}", f"-DFT8R_FMIN={fmin}", f"-DFT8R_FMAX={fmax}",
                    f"-DFT8R_TOSR={to}", f"-DFT8R_FOSR={fo}"], check=True)
    info = subprocess.run([str(exe), "info"], capture_output=True, text=True).stdout.strip()
    hit = tot = extra = 0
    for t in files:
        w = t[:-4] + ".wav"
        raw = scratch / "s.raw"
        C.prepare(w, rate).tofile(raw)
        out = subprocess.run([str(exe), "decode", str(raw)], capture_output=True, text=True).stdout.splitlines()
        got = {C.norm(l.split("|", 1)[1]) for l in out}
        allexp = [C.norm(m) for f, m in C.parse_expected(t)]
        exp = [(f, C.norm(m)) for f, m in C.parse_expected(t) if C.in_band(f, fmin, fmax)]
        tot += len(exp); hit += sum(1 for f, m in exp if any(C.same_message(g, m) for g in got))
        extra += sum(1 for g in got if not any(C.same_message(g, m) for m in allexp))
    print(f"rate={rate} band={fmin}-{fmax} osr={to}x{fo}: {info}; in-band expected {tot}, decoded {hit}, other messages {extra}", flush=True)
