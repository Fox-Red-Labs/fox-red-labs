#!/usr/bin/env python3
"""Control-loop highest rate: decode the stored reports, or run an image on a board you own.

  python3 run_control.py --check                  no hardware: decode every report in EVIDENCE.md and compare with the stored rows
  FRL_PROBE=<your probe's serial> python3 run_control.py <board> <build folder> [log prefix] [runs=3] [wait seconds=25]

--check needs only Python 3. For each board it reads the report blocks in EVIDENCE.md, takes the 48-word `fom` array out of each,
works out the highest rate as timer clock / p_pass (the shortest period that held, in timer counts), and prints the median of the
runs beside the stored value. It compares with the rows in data/results/<board>.csv (test control_loop_max_rate) when that folder
exists in your copy, and with the values written in this file otherwise. It exits 1 when any value differs by more than 0.005 kHz.

Running needs a board and a debug probe. <board> is mspm0g3519, mspm0g5187, mspm0g3507, mspm0l1306 or mspm33c321a;
<build folder> is a build_control.sh folder (build-O2, holding ctrl.out; on the MSPM33C321A holding ticlang/*.out). The probe serial is
the one `python3 tools/frl/frl.py detect` lists. Each run loads the image, lets it run for the wait (the sweep and the load pass take
4 s on the slowest chips and up to 18 s if every failing trial runs to its limit), reads the `fom` array from RAM and prints
  R,control,<board>,<build>,highest_khz=<kHz>,first_fail_khz=<kHz>,trials=<n>,confirm=<n>/2,cpu_hz=<hz>,timer_hz=<hz>
and writes the words to <log prefix>.run<k>.txt. If the line says confirm other than 2/2, or no line appears, the sweep did not finish:
run again with a longer wait. The LP-CC1354P10-1 is not run by this script (see README.md).
cc2755p10 and cc2340r5 (written 2026-12-20): <build folder> is a build_control.sh folder (out/control/cc2755p10/build-O2, holding
image.hex); the image is loaded with DSLite three times (erase, write, run) and the report comes back on the backchannel UART, not
from RAM: the sweep prints its `fom` words as `I,fom,0x...` lines, decoded by the same code. The run takes up to 5 minutes (the
fifth argument is then the capture time-out in seconds, default 300). The report goes to <log prefix>.run<k>.txt.
It does not restore the board: put your own firmware back with frl.
RUN on 2026-12-20 on the mspm0l1306, mspm33c321a, mspm0g5187 (-O2), cc2755p10 (-O2), cc2340r5 (-O2) and f2800137 (build-flash-sw); on the
mspm0g3519 the image loaded that day finished no sweep. NOT RUN FROM THIS COPY: mspm0g3507; for
it the decoding was checked with --check on the stored reports only.

LAUNCHXL-F2800137 (written 2026-12-20; RUN that day, three loads of build-flash-sw; the tmu build was not run): the image is the one build_control.sh f2800137 makes
(out/control/f2800137/build-flash-sw, holding bench.out) and it is a FLASH image. The run ERASES the main-flash sectors the image
covers and WRITES it there, once per run (CCStudio scripting loads it; see ../c2000-run/run_bench.js); the board's own program in
those sectors is gone and nothing here restores it. Back up first, restore afterwards with frl (README.md). The wait argument is
not used: the run ends when the program reaches its `bench_done` breakpoint (the lab's three loads took 7 to 9 s). Needs CCStudio 20
or later (its scripting run.sh) and FRL_PROBE. The report (host_ms, stack, the r_ lines and fom[0..47]) goes to <prefix>.run<k>.txt:
the same lines, in the same order, as the stored reports. `--check` also tests that the script's line filter keeps those reports whole.
  FRL_PROBE=<serial> python3 run_control.py f2800137 out/control/f2800137/build-flash-sw out/run/f2800137-control
"""
import csv, re, statistics, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(REPO / "tools" / "frl"))

WORDS, MAGIC = 48, 0xF0E50001
# board: (how the image is loaded, row variant, value of the stored row in kHz, clock in MHz)
BOARDS = {
    "mspm0g3519": ("dslite", "sw", 4.29), "mspm0g5187": ("dslite", "sw", 4.28), "mspm0g3507": ("openocd", "sw", 4.26),
    "mspm0l1306": ("openocd", "sw", 1.83), "mspm33c321a": ("dslite", "sw-eoc-flash", 177.98),
    "f2800137": ("ccs", "sw-eoc-flash", 209.42), "cc2755p10": ("uart", "sw-eoc-flash", 90.23),
    "cc1354p10": (None, "sw-eoc-flash", 46.20), "cc2340r5": ("uart", "sw-eoc-flash", 2.42),
}


def words(text):
    """The 48 `fom` words from a report: OpenOCD `mdw` lines, `I,fom,0x...:` serial lines, or `fom[i]=value` lines. None if incomplete."""
    kv = re.findall(r"^fom\[(\d+)\]=(-?\d+)", text, re.M)
    if kv:
        w = [None] * WORDS
        for i, v in kv:
            if int(i) < WORDS:
                w[int(i)] = int(v) & 0xFFFFFFFF
        return w if None not in w else None
    lines = [l for l in text.splitlines() if l.startswith("I,fom,")] or text.splitlines()
    w = []
    for l in lines:
        m = re.search(r"0x[0-9a-fA-F]+:\s+((?:[0-9a-fA-F]{8}\s*)+)$", l.strip())
        if m:
            w += [int(x, 16) for x in m.group(1).split()]
    return w[:WORDS] if len(w) >= WORDS else None


def decode(w):
    """(highest kHz, first failing kHz, trials, confirm, cpu_hz, timer_hz) or an error string. Layout 1 of portability/fom/fom.h:
    word 0 magic, 1 CPU clock, 2 timer clock, 7 layout; the first block starts at word 8: [1] p_pass, [2] p_fail, [3] trials, [4] confirm."""
    if w is None:
        return "incomplete: fewer than 48 words"
    if w[0] != MAGIC:
        return f"magic 0x{w[0]:08X}, not 0x{MAGIC:08X}: the sweep did not finish"
    if w[7] != 1:
        return f"layout {w[7]}, this script reads layout 1"
    timer, p_pass, p_fail, trials, confirm = w[2], w[9], w[10], w[11], w[12]
    if p_pass == 0:
        return "no rate passed"
    return (timer / p_pass / 1000.0, timer / p_fail / 1000.0 if p_fail else 0.0, trials, confirm, w[1], timer)


# The variables the F2800137 run prints before the fom array, in the order of the stored reports (c2000/main.c)
C28_VARS = ["r_overhead", "r_sin", "r_cos", "r_atan2", "r_sqrt", "r_div", "r_foc", "r_err_sin", "r_entry_min", "r_entry_max",
            "r_exit_min", "r_exit_max", "r_entry_sum", "r_exit_sum", "r_irqs"] + [f"fom[{i}]" for i in range(WORDS)]


def blocks(text):
    """EVIDENCE.md: {board: [report text, ...]} from the '### <board>, run <k>' headings and the fenced block under each."""
    out = {}
    for m in re.finditer(r"^### (\w+), run (\d+).*?\n```\n(.*?)\n```", text, re.M | re.S):
        out.setdefault(m.group(1), []).append(m.group(3))
    return out


def stored(board, variant, fallback):
    """The stored row's value: from data/results/<board>.csv when this copy has it, else the value written in BOARDS."""
    f = REPO / "data" / "results" / f"{board}.csv"
    if f.exists():
        for r in csv.DictReader(open(f, encoding="utf-8")):
            if r["test"] == "control_loop_max_rate" and r["variant"] == variant and r["status"] == "measured":
                return float(r["value"]), "row in data/results"
    return fallback, "value in this script"


def check():
    ev = blocks((HERE / "EVIDENCE.md").read_text(encoding="utf-8"))
    bad = 0
    print(f"{'board':12s} {'runs (kHz)':30s} {'median':>8s} {'stored':>8s}  from")
    for board, (_, variant, fb) in BOARDS.items():
        vals = []
        for t in ev.get(board, []):
            d = decode(words(t))
            if isinstance(d, str):
                print(f"{board:12s} a report did not decode: {d}"); bad += 1
            else:
                if d[3] != 2:
                    print(f"{board:12s} a report has confirm {d[3]} of 2"); bad += 1
                vals.append(d[0])
        if _ == "ccs":      # the run script's line filter must keep a stored report whole when the debugger's start-up lines come first
            sys.path.insert(0, str(HERE.parent / "c2000-run")); import c28run
            skip = ("host_ms", "stack_used")
            for t in ev.get(board, []):
                noisy = "GEL: C28xx_CPU1: GEL Output: \n\nRAM initialization done\n\nhost_ms=1\nstack_used_words=1 of 1\n" + t + "\n"
                if [l for l in c28run.parse(noisy).splitlines() if not l.startswith(skip)] != [l for l in t.splitlines() if l.strip() and not l.startswith(skip)]:
                    print(f"{board:12s} the run script's line filter changes a stored report"); bad += 1
        if not vals:
            print(f"{board:12s} no report in EVIDENCE.md"); bad += 1; continue
        med = statistics.median(vals)
        want, src = stored(board, variant, fb)
        ok = abs(round(med, 2) - want) <= 0.005
        bad += not ok
        print(f"{board:12s} {' '.join(f'{v:.2f}' for v in vals):30s} {med:8.2f} {want:8.2f}  {src}  {'OK' if ok else 'DIFFERENT'}")
    print("OK: every decoded value equals its stored row" if not bad else f"{bad} problem(s)")
    return 1 if bad else 0


def report_line(board, name, text):
    """The R line for one report (a UART capture or the words read from RAM), or the reason it does not decode."""
    r = decode(words(text))
    if isinstance(r, str):
        return r
    return f"R,control,{board},{name},highest_khz={r[0]:.2f},first_fail_khz={r[1]:.2f},trials={r[2]},confirm={r[3]}/2,cpu_hz={r[4]},timer_hz={r[5]}"


def run_uart(board, d, prefix, runs, limit):
    """cc2755p10 and cc2340r5: load the image from <d>, capture the UART report each time. Returns the number of runs that failed."""
    sys.path.insert(0, str(REPO / "portability" / "boards"))
    import cc_uart  # noqa: E402
    got = cc_uart.run(board, d, prefix, runs, limit)
    failed = runs - len(got)
    for f in got:
        line = report_line(board, d.name, f.read_text(errors="replace"))
        print(line if line.startswith("R,") else f"{f}: {line}; run again", flush=True)
        failed += not line.startswith("R,")
    return failed


def main():
    if sys.argv[1:] == ["--check"]:
        sys.exit(check())
    if len(sys.argv) < 3 or BOARDS.get(sys.argv[1], (None,))[0] is None:
        sys.exit(__doc__)
    if BOARDS[sys.argv[1]][0] == "uart":
        b, d = sys.argv[1], Path(sys.argv[2])
        sys.exit(1 if run_uart(b, d, sys.argv[3] if len(sys.argv) > 3 else f"out/run/{b}-control",
                               int(sys.argv[4]) if len(sys.argv) > 4 else 3, int(float(sys.argv[5])) if len(sys.argv) > 5 else 300) else 0)
    import labport, toolfind  # noqa: E402
    board, d = sys.argv[1], Path(sys.argv[2])
    prefix = sys.argv[3] if len(sys.argv) > 3 else f"out/run/{board}-control"
    runs = int(sys.argv[4]) if len(sys.argv) > 4 else 3
    wait_ms = int(float(sys.argv[5]) * 1000) if len(sys.argv) > 5 else 25000
    img = next(iter(sorted(d.glob("ticlang/*.out"))), None) if board == "mspm33c321a" else d / ("bench.out" if board == "f2800137" else "ctrl.out")
    if img is None or not img.exists():
        sys.exit(f"no image in {d}: run build_control.sh {board} first")
    if BOARDS[board][0] == "ccs":        # F2800137: CCStudio scripting, flash image, no OpenOCD or DSLite
        sys.path.insert(0, str(HERE.parent / "c2000-run")); import c28run
        Path(prefix).parent.mkdir(parents=True, exist_ok=True)
        for k in range(1, runs + 1):
            text = c28run.run(img, C28_VARS, f"{prefix}.run{k}.raw.txt")
            Path(f"{prefix}.run{k}.txt").write_text(text)
            r = decode(words(text))
            if isinstance(r, str):
                print(f"run {k}: {r} ({prefix}.run{k}.txt, debugger output in {prefix}.run{k}.raw.txt)"); continue
            print(f"R,control,{board},{d.name},highest_khz={r[0]:.2f},first_fail_khz={r[1]:.2f},trials={r[2]},confirm={r[3]}/2,cpu_hz={r[4]},timer_hz={r[5]}", flush=True)
        return
    probe = labport.probe(board, required=True)
    nm = Path(toolfind.find("ticlang")["path"]) / "bin" / "tiarmnm"
    sym = subprocess.run([str(nm), str(img)], capture_output=True, text=True).stdout
    addr = next((l.split()[0] for l in sym.splitlines() if l.split()[-1:] == ["fom"]), None)
    if not addr:
        sys.exit("symbol fom not found in the image")
    flasher = BOARDS[board][0]
    Path(prefix).parent.mkdir(parents=True, exist_ok=True)
    if flasher == "dslite" or board != "mspm33c321a":
        ocd = toolfind.find("openocd")
        scripts = ocd.get("scripts")
        base = [ocd["exe"]] + (["-s", scripts] if scripts else []) + ["-f", "interface/xds110.cfg", "-c", f"adapter serial {probe}",
                "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg", "-c", "gdb_port disabled", "-c", "tcl_port disabled", "-c", "telnet_port disabled", "-c", "init"]
    if flasher == "dslite":
        ccxml = str(labport.ccxml(board, f"tools/frl/ccxml/{board}_xds110.ccxml")); dslite = toolfind.find("dslite")["exe"]
    for k in range(1, runs + 1):
        if flasher == "dslite":
            if subprocess.run([dslite, "flash", "-c", ccxml, "-e", "-f", "-v", str(img)], capture_output=True).returncode:
                print(f"run {k}: flash failed"); continue
            if board == "mspm33c321a":   # DSLite leaves the program running after the flash; read the array with DSLite as well
                import time; time.sleep(wait_ms / 1000)
                with tempfile.NamedTemporaryFile(suffix=".bin") as f:
                    subprocess.run([dslite, "memory", "-c", ccxml, "-r", f"0x{addr},{4 * WORDS}", "-s", "8", "-o", f.name], capture_output=True, text=True)
                    b = Path(f.name).read_bytes()
                w = [int.from_bytes(b[i:i + 4], "little") for i in range(0, len(b) - 3, 4)]
                text = "\n".join(f"fom[{i}]={x}" for i, x in enumerate(w)) + "\n"
            else:
                steps = ["reset run"]
        else:
            steps = ["reset halt", f"program {img} verify", "reset run"]
        if board != "mspm33c321a":
            cmd = base + [x for s in steps + [f"sleep {wait_ms}", "halt", f"mdw 0x{addr} {WORDS}", "shutdown"] for x in ("-c", s)]
            r = subprocess.run(cmd, capture_output=True, text=True); text = r.stdout + r.stderr  # OpenOCD prints mdw on stderr
        Path(f"{prefix}.run{k}.txt").write_text(text)
        r = decode(words(text))
        if isinstance(r, str):
            print(f"run {k}: {r} ({prefix}.run{k}.txt); try a longer wait"); continue
        print(f"R,control,{board},{d.name},highest_khz={r[0]:.2f},first_fail_khz={r[1]:.2f},trials={r[2]},confirm={r[3]}/2,cpu_hz={r[4]},timer_hz={r[5]}", flush=True)


if __name__ == "__main__":
    main()
