#!/usr/bin/env python3
"""Load the interrupt-latency image on a board you own and read the result from RAM.

  FRL_PROBE=<your probe's serial> python3 run_irq.py <board> <image folder> [log prefix] [runs=3]

<board> is one of mspm0c1104 mspm0g3519 mspm0l2228 mspm0g5187 mspm0g3507 mspm0l1306. <image folder> is one of build_irq.sh's
build-<opt> folders (it holds timing.out). The probe serial is the one `python3 tools/frl/frl.py detect` lists.
Each run loads the image, lets it run for 6 seconds, halts the core and reads the 11 words of `struct tm` from RAM with OpenOCD.
Boards with a DSLite target file in tools/frl/ccxml (G3519, G5187, L2228) are loaded with DSLite, the others with OpenOCD.
It prints one line per run:  R,irq,<board>,<build>,best=<cycles>,worst=<cycles>,samples=<n>,cpuclk_hz=<hz>
and writes the report to <log prefix>.run<k>.txt. It does not restore the board: put your own firmware back with frl.
Run on the LP-MSPM0L1306, LP-MSPM0L2228, LP-MSPM0G3519 and LP-MSPM0G5187 on 2026-12-20. Not run on the LP-MSPM0G3507 or
LP-MSPM0C1104 since the probe and tool lookup were added; for those its decoding of the RAM words was checked on stored reports only.
"""
import re, subprocess, sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools" / "frl"))

BOARDS = {"mspm0c1104": False, "mspm0g3519": True, "mspm0l2228": True, "mspm0g5187": True, "mspm0g3507": False, "mspm0l1306": False}
WORDS = 11  # magic, cpuclk_hz, clkstatus, timer_read, empty_loop, gpio_toggle_loop, gpio_toggle_str16, systick_pair, irq_best, irq_worst, irq_samples


def decode(text):
    """The `mdw` output (or a stored ram.txt) to the 11 words; None if the magic word is not 0x7141E001 (the program did not finish)."""
    w = []
    for line in text.splitlines():
        m = re.match(r"\s*0x[0-9a-fA-F]+:\s+((?:[0-9a-fA-F]{8}\s*)+)$", line)
        if m:
            w += [int(x, 16) for x in m.group(1).split()]
        elif re.fullmatch(r"\s*(?:[0-9a-fA-F]{8}\s*)+", line):
            w += [int(x, 16) for x in line.split()]
    return w[:WORDS] if len(w) >= WORDS and w[0] == 0x7141E001 else None


def main():
    if len(sys.argv) < 3 or sys.argv[1] not in BOARDS:
        sys.exit(__doc__)
    import labport, toolfind  # noqa: E402
    board, d = sys.argv[1], Path(sys.argv[2])
    prefix = sys.argv[3] if len(sys.argv) > 3 else f"out/run/{board}-irq"
    runs = int(sys.argv[4]) if len(sys.argv) > 4 else 3
    img = d / "timing.out"
    if not img.exists():
        sys.exit(f"no {img}: run build_irq.sh {board} first")
    probe = labport.probe(board, required=True)
    ocd = toolfind.find("openocd")
    scripts = ocd.get("scripts")
    nm = Path(toolfind.find("ticlang")["path"]) / "bin" / "tiarmnm"
    sym = subprocess.run([str(nm), str(img)], capture_output=True, text=True).stdout
    addr = next((l.split()[0] for l in sym.splitlines() if l.split()[-1:] == ["tm"]), None)
    if not addr:
        sys.exit("symbol tm not found in the image")
    base = [ocd["exe"]] + (["-s", scripts] if scripts else []) + ["-f", "interface/xds110.cfg", "-c", f"adapter serial {probe}",
            "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg", "-c", "gdb_port disabled", "-c", "tcl_port disabled", "-c", "telnet_port disabled", "-c", "init"]
    Path(prefix).parent.mkdir(parents=True, exist_ok=True)
    for k in range(1, runs + 1):
        if BOARDS[board]:
            ccxml = str(labport.ccxml(board, f"tools/frl/ccxml/{board}_xds110.ccxml"))
            if subprocess.run([toolfind.find("dslite")["exe"], "flash", "-c", ccxml, "-e", "-f", "-v", str(img)], capture_output=True).returncode:
                print(f"run {k}: flash failed"); continue
            steps = ["reset run"]
        else:
            steps = ["reset halt", f"program {img} verify", "reset run"]
        cmd = base + [x for s in steps + ["sleep 6000", "halt", f"mdw 0x{addr} {WORDS}", "shutdown"] for x in ("-c", s)]
        r = subprocess.run(cmd, capture_output=True, text=True); out = r.stdout + r.stderr  # OpenOCD prints mdw on stderr
        Path(f"{prefix}.run{k}.txt").write_text(out)
        w = decode(out)
        if w is None:
            print(f"run {k}: no finished report in {prefix}.run{k}.txt"); continue
        print(f"R,irq,{board},{d.name},best={w[8]},worst={w[9]},samples={w[10]},cpuclk_hz={w[1]}", flush=True)


if __name__ == "__main__":
    main()
