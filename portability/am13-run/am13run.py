#!/usr/bin/env python3
"""Load a built LP-AM13E230 image and read RAM back. Shared by run_coremark.py and run_fft.py.

Written 2026-12-20. RUN that day on the LP-AM13E230 from run_coremark.py, run_fft.py and run_occ.py (-O3 images, three runs each);
NOT RUN from pqc-aes/am13e230/run_aes.py. The steps follow what the lab did on this board (the preflight check and
`frl flash`, then one OpenOCD session that zeroes the result words, resets, waits and reads: am13e230/stm32g4-hal/compat/bench/runtest.sh,
28 of 28 starts). The callers' decoding is also checked on stored reports.

WHAT IT DOES TO THE BOARD: it WRITES FLASH. `frl flash` erases and writes the main-flash sectors the image covers (bank 0, from address
0); the board's own program there is gone. It does not touch NONMAIN, and it does not restore anything. Back up first and restore
afterwards: `python3 tools/frl/frl.py backup --board am13e230 --probe <serial>` and `... restore "<backup folder>" --probe <serial>`.
Never stop it while it writes (a stopped write has left this board in a boot loop: am13e230/AGENTS.md, trap 10). If every attach fails
afterwards while `frl identify` still answers, read the row for GSC VTOR_NS in that file before doing anything else.
The result words are in RAM and survive a CPU reset, so each caller names the words to zero before the reset.

Needs: FRL_PROBE (the probe's serial; `python3 tools/frl/frl.py detect` lists it), TI's OpenOCD (toolfind kind ti_openocd, FRL_TI_OPENOCD),
the repository's frl and tools/preflight_image.py. It holds no probe lock itself: wrap it in
`python3 tools/frl/lock.py exec --serial <serial> -- <command>` if another session may use the probe.
"""
import os, re, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(REPO / "tools" / "frl"))


def probe():
    s = os.environ.get("FRL_PROBE", "").strip()
    if not s:
        sys.exit("FRL_PROBE is not set: give your probe's serial (python3 tools/frl/frl.py detect lists it), as FRL_PROBE=<serial>")
    return s


def sym(mapfile, name):
    """Address of a linker-map symbol (a line 'ADDR NAME'), or None."""
    m = re.search(r"^\s*([0-9a-f]{8})\s+%s\s*$" % re.escape(name), Path(mapfile).read_text(), re.M)
    return int(m.group(1), 16) if m else None


def ocd_command(serial, tcl):
    """The OpenOCD command line for one session over plain SWD at 100 kHz (am13e230/tools/openocd-swd.cfg), as a list."""
    import toolfind  # noqa: E402
    o = toolfind.find("ti_openocd")
    scripts = o.get("scripts") or str(Path(o["exe"]).parent.parent / "share" / "openocd" / "scripts")
    return [o["exe"], "-s", scripts, "-c", f"adapter serial {serial}", "-f", str(REPO / "am13e230" / "tools" / "openocd-swd.cfg"), "-c", tcl]


def preflight(img, mapfile):
    """tools/preflight_image.py: exit 0 only. Anything else stops the run before a probe is used."""
    r = subprocess.run([sys.executable, str(REPO / "tools" / "preflight_image.py"), "am13e230", str(img), "--map", str(mapfile)], capture_output=True, text=True)
    print((r.stdout.strip().splitlines() or ["(no preflight output)"])[-1])
    if r.returncode:
        sys.exit(f"preflight_image.py exited {r.returncode}: the image was not written. See its output above.")


def flash(img, mapfile, serial):
    """Write the image to main flash through frl. Returns on success; stops with frl's last line otherwise."""
    preflight(img, mapfile)
    r = subprocess.run([sys.executable, str(REPO / "tools" / "frl" / "frl.py"), "flash", "--board", "am13e230", "--probe", serial, "--image", str(img)],
                       capture_output=True, text=True)
    last = (r.stdout.strip().splitlines() or ["(no output)"])[-1]
    if r.returncode:
        sys.exit(f"frl flash failed (exit {r.returncode}): {last}")
    return last


def run_and_read(img, mapfile, serial, wait_s, zero, reads, noflash=False, timeout=240):
    """Flash (unless noflash), then in one OpenOCD session: write 0 to each address in zero, reset run, wait, and read each (addr, nbytes) in reads.
    Returns a list of bytes, one per read. The wait is in seconds."""
    if not noflash:
        print("frl flash:", flash(img, mapfile, serial))
    with tempfile.TemporaryDirectory(prefix="frl-am13-") as d:
        steps = ["init"] + [f"mww 0x{a:x} 0" for a in zero] + ["reset run", f"sleep {int(wait_s * 1000)}", "halt"]
        files = []
        for i, (a, n) in enumerate(reads):
            f = Path(d) / f"r{i}.bin"
            files.append(f)
            steps.append(f"dump_image {f} 0x{a:x} {n}")
        steps += ["resume", "shutdown"]
        r = subprocess.run(ocd_command(serial, "; ".join(steps)), capture_output=True, text=True, timeout=timeout + wait_s)
        if r.returncode or not all(f.exists() for f in files):
            tail = (r.stdout + r.stderr).strip().splitlines()[-3:]
            sys.exit("OpenOCD did not read the result: " + " | ".join(tail))
        return [f.read_bytes() for f in files]


if __name__ == "__main__":
    sys.exit(__doc__)
