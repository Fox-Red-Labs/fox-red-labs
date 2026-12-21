#!/usr/bin/env python3
"""Load a CC2755P10 or CC2340R5 bench image on a board you own and capture its report from the backchannel UART.

Written 2026-12-20. RUN that day on the cc2755p10 and the cc2340r5 (control loop, FFT and room occupancy, three loads each).
Used by the comparison folders' run_*.py (control-loop, fft, ai-inference,
coremark); it is a thin wrapper over portability/pqc-aes/common/run_uart.sh.

  FRL_PROBE=<your probe's serial> python3 cc_uart.py <board> <image folder> <log prefix> [runs=3] [timeout seconds=300]

<image folder> is a build_cc_bench.sh output folder (image.hex, build-id.txt, ccfg.txt). What it does to the board: each run erases the
flash, writes the image and starts it (DSLite `flash -e -f -u`), three times by default. It does not restore the board: back it up
first (`python3 tools/frl/frl.py backup`) and put your firmware back with `frl restore`. The probe serial must be in FRL_PROBE; nothing
starts without it. Writes <log prefix>.run<k>.txt (the report), .run<k>.stamps.txt and .run<k>.flash.txt.
"""
import os, re, subprocess, sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
RUN_UART = REPO / "portability" / "pqc-aes" / "common" / "run_uart.sh"
BOARDS = ("cc2755p10", "cc2340r5")


def complete(text):
    """True when a captured report is whole: it starts with BENCH START, names its build and ends with BENCH DONE."""
    return bool(re.search(r"^BENCH START", text, re.M) and re.search(r"^I,build,", text, re.M) and re.search(r"^BENCH DONE", text, re.M))


def run(board, image, prefix, runs=3, limit=300):
    """Load <image> <runs> times and capture each report. Returns the report files that are complete."""
    if board not in BOARDS:
        sys.exit(f"board must be one of {', '.join(BOARDS)}")
    if not os.environ.get("FRL_PROBE", "").strip():
        sys.exit("FRL_PROBE is not set: give your probe's serial (python3 tools/frl/frl.py detect lists it), as FRL_PROBE=<serial>")
    if not (Path(image) / "image.hex").exists():
        sys.exit(f"no image.hex in {image}: build it first (portability/boards/build_cc_bench.sh)")
    Path(prefix).parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([str(RUN_UART), board, str(image), str(prefix), str(runs), str(limit)])
    good = []
    for k in range(1, runs + 1):
        f = Path(f"{prefix}.run{k}.txt")
        if f.exists() and complete(f.read_text(errors="replace")):
            good.append(f)
        else:
            print(f"run {k}: no complete report in {f}")
    return good


if __name__ == "__main__":
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    r = run(sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]) if len(sys.argv) > 4 else 3, int(sys.argv[5]) if len(sys.argv) > 5 else 300)
    for f in r:
        print(f)
