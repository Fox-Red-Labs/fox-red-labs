#!/usr/bin/env python3
"""Run a built LAUNCHXL-F2800137 image through CCStudio scripting and keep the report lines. Shared by run_control.py and run_fft.py.

Written 2026-12-20. RUN that day on the LAUNCHXL-F2800137: the FFT RAM image and the control-loop flash image (build-flash-sw), three
loads each. NOT RUN: the FFT flash image and the control-loop tmu build. Its parser is also checked on the stored raw reports
(python3 portability/c2000-run/c28run.py --check).

  FRL_PROBE=<your probe's serial> python3 c28run.py <image.out> <variable list> [log file]

What it does to the board: see run_bench.js. In short, a RAM image touches RAM only; a flash image erases and writes the main-flash
sectors it covers and nothing restores them. A flash image is first checked with tools/preflight_image.py (read-only; exit 0 needed). Back up first with `frl backup`. It needs CCStudio 20 or later (its scripting run.sh,
found the way frl finds it: FRL_CCS_SCRIPTING or TI's install folders) and the probe's serial in FRL_PROBE. Close CCStudio and UniFlash
first so nothing else holds the probe. No debug server is started by hand: run.sh starts one for the one session and ends it.
"""
import os, re, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(REPO / "tools" / "frl"))

KEEP = re.compile(r"^(host_ms=\d+|stack_used_words=\d+ of \d+|[A-Za-z_][\w.\[\]*]*=[-+0-9.eE]+|[A-Za-z_][\w.\[\]*]*=(?:NaN|-?Infinity))$")


def parse(raw):
    """The report lines of one run_bench.js output: host_ms, stack_used_words and the name=value lines. The debugger's GEL
    start-up lines, blank lines and anything else are dropped. Returns the report text, one line each, ending in a newline."""
    return "".join(l.strip() + "\n" for l in raw.splitlines() if KEEP.match(l.strip()))


def is_flash_image(mapfile):
    """True when the linker map shows any FLASH region in use (a flash image: loading it erases and writes flash)."""
    for l in Path(mapfile).read_text(errors="replace").splitlines():
        f = l.split()
        if len(f) >= 5 and f[0].startswith("FLASH") and re.fullmatch(r"[0-9a-f]{8}", f[3]) and int(f[3], 16) > 0:
            return True
    return False


def probe_ccxml(serial, workdir):
    """The repository's C28x connection file with the probe serial filled into both serial fields, written under workdir."""
    t = (REPO / "tools" / "frl" / "ccxml" / "c28x_xds110.ccxml").read_text(encoding="utf-8").replace("{SERIAL}", serial)
    p = Path(workdir) / "f2800137.ccxml"
    p.write_text(t, encoding="utf-8")
    return p


def run(image, variables, log=None, timeout=300):
    """Load <image>.out, run to bench_done, return the report text (see parse). Exits with a message when FRL_PROBE or CCStudio is missing.
    image: a build_control.sh or build_fft.sh .out; its map file (bench.map or fft.map beside it) gives the stack figure."""
    import toolfind  # noqa: E402
    probe = os.environ.get("FRL_PROBE", "").strip()
    if not probe:
        sys.exit("FRL_PROBE is not set: give your probe's serial (python3 tools/frl/frl.py detect lists it), as FRL_PROBE=<serial>")
    image = Path(image).resolve()
    if not image.exists():
        sys.exit(f"no image {image}: build it first")
    maps = [m for m in (image.with_suffix(".map"), image.parent / "bench.map") if m.exists()]
    if maps and is_flash_image(maps[0]):       # a flash image is checked first (tools/preflight_image.py, read-only); a RAM image has no flash entry point to check
        r = subprocess.run([sys.executable, str(REPO / "tools" / "preflight_image.py"), "f2800137", str(image)], capture_output=True, text=True)
        print((r.stdout.strip().splitlines() or ["(no preflight output)"])[-1])
        if r.returncode:
            sys.exit(f"preflight_image.py exited {r.returncode}: the image was not written. See its output above.")
    with tempfile.TemporaryDirectory(prefix="frl-c28run-") as d:
        ccxml = probe_ccxml(probe, d)
        cmd = [toolfind.find("ccs_scripting")["exe"], str(HERE / "run_bench.js"), str(ccxml), str(image), ",".join(variables), str(maps[0]) if maps else ""]
        try:
            p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
        except subprocess.TimeoutExpired as e:
            raw = e.stdout if isinstance(e.stdout, str) else ""
            print("CCStudio did not finish in time; the board state is unknown (back up and restore with frl)", file=sys.stderr)
            return parse(raw)
    raw = p.stdout + p.stderr
    if log:
        Path(log).parent.mkdir(parents=True, exist_ok=True)
        Path(log).write_text(raw)       # the whole debugger output, kept beside the parsed report
    return parse(raw)


def selftest():
    """No hardware: the parser keeps the report lines of a raw capture and drops GEL noise, using the stored raw reports when present."""
    raw = "GEL: C28xx_CPU1: GEL Output: \n\nRAM initialization done\n\nhost_ms=89\nstack_used_words=62 of 768\nr_magic=3235774467\nr_err_sin=5.960464477539063e-8\nfom[3]=1200\n"
    want = "host_ms=89\nstack_used_words=62 of 768\nr_magic=3235774467\nr_err_sin=5.960464477539063e-8\nfom[3]=1200\n"
    assert parse(raw) == want, parse(raw)
    import tempfile
    with tempfile.TemporaryDirectory() as t:
        (Path(t) / "a.map").write_text("  RAMM0   00000128 000002d8 00000058 00000280 RWIX\n  FLASH_BOOT 00080002 00001ffe 0000008c 00001f72 RWIX\n")
        (Path(t) / "b.map").write_text("  RAMM0   00000128 000002d8 00000004 000002d4 RWIX\n  FLASH_BOOT 00080002 00001ffe 00000000 00001ffe RWIX\n")
        assert is_flash_image(Path(t) / "a.map") and not is_flash_image(Path(t) / "b.map")
    n = 0
    for f in sorted((REPO / "c2000-launchpad" / "bench").glob("*/build-*/run*.txt")):
        t = f.read_text(errors="replace")
        if "fom[47]=" in t or "r_cfft256=" in t:
            p = parse(t)
            assert "GEL" not in p and "fom[" in p or "r_cfft256" in p, f
            n += 1
    print(f"OK: parser keeps the report lines; {n} stored raw capture(s) from the lab's bench folders parsed" if n else "OK: parser (no stored raw captures in this copy)")
    return 0


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        sys.exit(selftest())
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    print(run(sys.argv[1], sys.argv[2].split(","), sys.argv[3] if len(sys.argv) > 3 else None), end="")
