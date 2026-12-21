#!/usr/bin/env python3
"""256-point FFT times: decode the stored reports, or run an image on a board you own.

  python3 run_fft.py --check                      no hardware: decode every report in EVIDENCE.md and compare with the stored rows
  FRL_PROBE=<your probe's serial> python3 run_fft.py <board> <build folder> [log prefix] [runs=3] [wait seconds=15]

--check needs only Python 3. For each board it reads the report blocks in EVIDENCE.md, takes the cycle count of the 256-point
complex FFT (q15, q31 and f32) out of each, works out the time as cycles / clock, and prints the median of the runs beside the
stored value. It compares with the rows in data/results/<board>.csv (test fft256) when that folder exists in your copy, and with
the values written in this file otherwise. It exits 1 when a value differs by more than half a unit of its last digit, or when a
report names a different clock from the row. It also prints a note where a row says more runs than EVIDENCE.md holds reports.

Running needs a board and a debug probe. <board> is mspm0g3519, mspm0g5187, mspm0l1306, mspm33c321a, cc2755p10 or cc2340r5; <build folder> is a
build_fft.sh folder (out/fft/mspm0g3519/f32, holding fft.out). The probe serial is the one `python3 tools/frl/frl.py detect` lists,
and it must be given in FRL_PROBE: this script does not look for one anywhere else, and stops before it starts any tool if it is
missing. Each run loads the image, lets it run for the wait, reads the result from RAM and prints
  R,fft,<board>,<image>,<test>_cycles=<n>,<test>_ms=<ms>,cpu_hz=<hz>
for the 256-point FFTs the image holds, and writes the words (MSPM0) or the report text (MSPM33C321A) to <log prefix>.run<k>.txt.
The LP-CC1354P10-1 is not run by this script (see README.md).
cc35x1 (written 2026-12-20): `FRL_PROBE=<serial> python3 run_fft.py cc35x1 <build_fft.sh's out/fft/cc35x1/fft-O3> [log prefix] [runs=1] [wait
seconds=90]`: the signed image is written into the board's external flash with the Wi-Fi Toolbox (portability/boards/run_cc35x1.sh; the
board cannot be read back, so nothing here restores it), the board is reset and its UART is read for the wait; the report is decoded
as below. The image does not start the radio or join a network.
cc2755p10 and cc2340r5 (written 2026-12-20): <build folder> is a build_fft.sh folder (out/fft/cc2755p10/fft, holding image.hex);
the image is erased, written and started with DSLite three times and the report comes back on the backchannel UART as the
`R,dsp,cfft_<q15|q31|f32>_256,<cycles>,ok` lines the stored reports have, decoded by the same code. The run takes up to 5 minutes
(the fifth argument is then the capture time-out in seconds, default 300). It does not restore the board: put your own firmware
back with frl.

LAUNCHXL-F2800137 (written 2026-12-20; the RAM image RAN that day, three loads; the flash image was not run): <build folder> is out/fft/f2800137/ram or
out/fft/f2800137/flash (build_fft.sh f2800137), holding fft.out. CCStudio scripting loads it (../c2000-run/run_bench.js; needs
CCStudio 20 or later and FRL_PROBE) and runs it to its `bench_done` breakpoint, then reads r_magic, r_sysclk, r_cfft256 and the
other result variables; the wait argument is not used. The ram image is written to RAM only (flash untouched, gone at reset). The
flash image ERASES the main-flash sectors it covers and WRITES the image there; nothing restores the board's own program, so back up
first and restore afterwards with frl. It prints the same R, line as the other boards, for example
`R,fft,f2800137,ram,f32_cycles=12818,f32_ms=0.1068,cpu_hz=120000000`. The result lines go to <log prefix>.run<k>.txt. The accuracy
check of c2000/check.py (which needs the result buffers saved as JSON) is not done by this script.
  FRL_PROBE=<serial> python3 run_fft.py f2800137 out/fft/f2800137/ram out/run/f2800137-fft

LP-AM13E230 (written 2026-12-20; RUN that day, -O3, three runs): <build folder> is out/am13e230/fft-O3 (build_fft.sh am13e230,
holding fft.out and fft.map). The first run WRITES FLASH: preflight_image.py, then `frl flash` erase and write the main-flash sectors the
image covers (the board's own program there is gone, nothing restores it: back up first and restore afterwards with frl); later runs only
reset and read. One OpenOCD session per run zeroes tb_flag, resets, waits (the wait argument, default 15 s, 20 s in the lab's runs),
halts, and dumps tb_flag and the 6,144-byte tb_log report from RAM; the run counts only when tb_flag is 0x7b0d0001. Needs FRL_PROBE and
TI's OpenOCD (see ../am13-run/am13run.py). Prints the R, line as for the other boards; the report text goes to <log prefix>.run<k>.txt.
  FRL_PROBE=<serial> python3 run_fft.py am13e230 out/am13e230/fft-O3 out/run/am13e230-fft
RUN on 2026-12-20 on the cc2755p10 and the am13e230 (three loads each) and on the cc2340r5, mspm0g5187, mspm0g3519, mspm33c321a and mspm0l1306 (three runs each; README.md).
Its decoding was checked with --check on the stored reports.
"""
import csv, os, re, statistics, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(REPO / "tools" / "frl"))

# Row names the stored data uses, per board and image: {image: {test in the report: variant of the row}}
IMAGES = {
    "f2800137": {"ram": {"f32": "f32"}, "flash": {"f32": "f32-flash"}},
    "am13e230": {"fft": {"q15": "q15", "q31": "q31", "f32": "f32"}},
    "mspm33c321a": {"fft": {"q15": "q15", "q31": "q31", "f32": "f32"}},
    "cc2755p10": {"fft": {"q15": "q15", "q31": "q31", "f32": "f32"}},
    "cc1354p10": {"fft": {"q15": "q15", "q31": "q31", "f32": "f32"}},
    "cc2340r5": {"fft": {"q15": "q15", "q31": "q31", "f32": "f32"}},
    "cc35x1": {"fft": {"q15": "q15", "q31": "q31", "f32": "f32"}},
    "mspm0g3519": {"main": {"q15": "q15", "q31": "q31"}, "f32": {"f32": "f32"}},
    "mspm0g5187": {"main": {"q15": "q15", "q31": "q31"}, "f32": {"f32": "f32"}},
    "mspm0l1306": {"main": {"q15": "q15", "q31": "q31"}, "f32": {"f32": "f32"}},
}
# (value in ms as stored, runs, clock in MHz): used when data/results is not in your copy
FALLBACK = {
    ("f2800137", "f32"): ("0.107", 5, 120), ("f2800137", "f32-flash"): ("0.106", 5, 120),
    ("am13e230", "q15"): ("0.0755", 3, 200), ("am13e230", "q31"): ("0.1358", 3, 200), ("am13e230", "f32"): ("0.1168", 3, 200),
    ("mspm33c321a", "q15"): ("0.135", 3, 160), ("mspm33c321a", "q31"): ("0.240", 3, 160), ("mspm33c321a", "f32"): ("0.204", 3, 160),
    ("cc2755p10", "q15"): ("0.160", 3, 96), ("cc2755p10", "q31"): ("0.268", 3, 96), ("cc2755p10", "f32"): ("0.224", 3, 96),
    ("cc1354p10", "q15"): ("0.340", 3, 48), ("cc1354p10", "q31"): ("0.558", 3, 48), ("cc1354p10", "f32"): ("0.473", 3, 48),
    ("cc2340r5", "q15"): ("1.685", 3, 48), ("cc2340r5", "q31"): ("5.382", 3, 48), ("cc2340r5", "f32"): ("18.300", 3, 48),
    ("cc35x1", "q15"): ("0.0923", 2, 160), ("cc35x1", "q31"): ("0.1520", 2, 160), ("cc35x1", "f32"): ("0.1304", 2, 160),
    ("mspm0g3519", "q15"): ("0.918", 3, 80), ("mspm0g3519", "q31"): ("3.215", 3, 80), ("mspm0g3519", "f32"): ("11.055", 3, 80),
    ("mspm0g5187", "q15"): ("0.918", 3, 80), ("mspm0g5187", "q31"): ("3.273", 3, 80), ("mspm0g5187", "f32"): ("10.953", 3, 80),
    ("mspm0l1306", "q15"): ("2.25", 1, 32), ("mspm0l1306", "q31"): ("7.684", 1, 32), ("mspm0l1306", "f32"): ("25.675", 3, 32),
}
# MSPM0 result table (mspm0/dsp_bench.h): word 0 magic, 1 CPU clock, 2 timer-read cost, 3 tests, then (cycles, error) pairs
MSPM0_ROW = {"q15": 2, "q31": 9, "f32": 10}
MSPM0_MAGIC, WORDS = 0xD59B0001, 26
TB_FLAG_DONE, TB_LOG_BYTES = 0x7B0D0001, 6144


def decode(text):
    """(clock in Hz or None, {test: cycles}) from one report; the tests are q15, q31 and f32 (the 256-point complex FFT)."""
    cyc, clock = {}, None
    m = re.search(r"I,cpu_hz,(\d+)", text) or re.search(r"\bclk (\d+)", text) or re.search(r"^r_sysclk=(\d+)", text, re.M)
    if m:
        clock = int(m.group(1))
    for t in ("q15", "q31", "f32"):                                   # serial text of the shared test (also `# R,...` copies)
        m = re.search(rf"^(?:# )?R,dsp,cfft_{t}_256,(\d+),(ok|FAIL)", text, re.M)
        if m:
            cyc[t] = int(m.group(1))
            if m.group(2) != "ok":
                cyc[t] = None
    m = re.search(r"^r_cfft256=(\d+)", text, re.M)                  # F2800137 read-out
    if m:
        cyc["f32"] = int(m.group(1))
    for t in ("q15", "q31", "f32"):                                   # MSPM0 decoded text
        m = re.search(rf"^cfft {t} 256\s+(\d+) cycles", text, re.M)
        if m:
            cyc[t] = int(m.group(1))
    w = []                                                            # MSPM0 memory read
    for l in text.splitlines():
        m = re.match(r"\s*0x[0-9a-fA-F]+:\s+((?:[0-9a-fA-F]{8}\s*)+)$", l)
        if m:
            w += [int(x, 16) for x in m.group(1).split()]
    if len(w) >= 24 and w[0] == MSPM0_MAGIC:       # 24 words when the table had 10 rows (the L1306 read of 2026-10-06), 26 with 11
        clock = w[1]
        for t, i in MSPM0_ROW.items():
            if len(w) >= 6 + 2 * i and w[4 + 2 * i]:
                cyc[t] = w[4 + 2 * i]
    return clock, cyc


# F2800137 result variables, in the order of the stored reports (c2000/main.c); r_magic is 0xC0DE0003 when every test finished
C28_VARS = ["r_magic", "r_sysclk", "r_overhead", "r_cfft256", "r_cfft1024", "r_rfft256", "r_rfft1024", "r_cfft1024_out"]
C28_MAGIC = 0xC0DE0003


def c28_magic_ok(text):
    m = re.search(r"^r_magic=(\d+)", text, re.M)
    return bool(m) and int(m.group(1)) == C28_MAGIC


def blocks(text):
    """EVIDENCE.md: [(board, image, label, report text)] from the '### <board>, <image>, <label>' headings and the fenced block under each."""
    return [(m.group(1), m.group(2), m.group(3), m.group(4)) for m in
            re.finditer(r"^### (\w+), (\w+), ([^\n]+)\n.*?\n```\n(.*?)\n```", text, re.M | re.S)]


def stored(board, variant):
    """(value as written, runs, clock MHz, where from): the row in data/results/<board>.csv when this copy has it, else FALLBACK."""
    f = REPO / "data" / "results" / f"{board}.csv"
    if f.exists():
        for r in csv.DictReader(open(f, encoding="utf-8")):
            if r["test"] == "fft256" and r["variant"] == variant and r["status"] == "measured":
                return r["value"], int(r["runs"] or 0), float(r["clock_mhz"] or 0), "row in data/results"
    v = FALLBACK[(board, variant)]
    return v[0], v[1], v[2], "value in this script"


def check():
    ev = blocks((HERE / "EVIDENCE.md").read_text(encoding="utf-8"))
    bad, notes = 0, []
    print(f"{'board':12s} {'image':6s} {'row':10s} {'cycles, each report':30s} {'median ms':>10s} {'stored':>8s}  from")
    for board, imgs in IMAGES.items():
        for img, tests in imgs.items():
            runs = [(lab, decode(txt)) for b, i, lab, txt in ev if b == board and i == img and lab.startswith("run ")]
            raws = [decode(txt) for b, i, lab, txt in ev if b == board and i == img and lab == "raw words"]
            if not runs:
                print(f"{board:12s} {img:6s} no report in EVIDENCE.md"); bad += 1; continue
            for test, variant in tests.items():
                cyc = [r[1].get(test) for _, r in runs]
                clk = {r[0] for _, r in runs if r[0]}
                want, nruns, mhz, src = stored(board, variant)
                if None in cyc or len(clk) > 1 or not clk and not mhz:
                    print(f"{board:12s} {img:6s} {variant:10s} a report did not decode, or clocks differ: {cyc} {clk}"); bad += 1; continue
                hz = clk.pop() if clk else int(mhz * 1e6)
                if mhz and hz != int(mhz * 1e6):
                    print(f"{board:12s} {img:6s} {variant:10s} the report says {hz} Hz, the row says {mhz:g} MHz"); bad += 1
                if board == "f2800137":
                    sys.path.insert(0, str(HERE.parent / "c2000-run")); import c28run
                    for _, t in [(b, t) for b, i, lab, t in ev if b == board and i == img and lab.startswith("run ")]:
                        if not c28_magic_ok(t):
                            print(f"{board:12s} {img:6s} {variant:10s} a stored report lacks r_magic=0xC0DE0003"); bad += 1
                        keep = [l for l in t.splitlines() if re.match(r"(host_ms|stack_used_words|r_\w+)=", l)]
                        if c28run.parse("GEL: C28xx_CPU1: GEL Output: \n\n" + t).splitlines() != keep:
                            print(f"{board:12s} {img:6s} {variant:10s} the run script's line filter changes a stored report"); bad += 1
                for rc in raws:                                       # the memory read must equal the decoded text it came from
                    if rc[1].get(test) is not None and rc[1][test] not in cyc:
                        print(f"{board:12s} {img:6s} {variant:10s} the raw words say {rc[1][test]}, no decoded run does"); bad += 1
                med = statistics.median(cyc) / hz * 1000.0
                d = len(want.split(".")[1]) if "." in want else 0
                ok = abs(med - float(want)) <= 0.5 * 10 ** -d + 1e-12
                bad += not ok
                print(f"{board:12s} {img:6s} {variant:10s} {' '.join(str(c) for c in cyc):30s} {med:10.4f} {want:>8s}  {src}  {'OK' if ok else 'DIFFERENT'}")
                if len(cyc) != nruns:
                    notes.append(f"{board} {variant}: the row says {nruns} run(s), EVIDENCE.md holds {len(cyc)} report(s)")
    am13 = sorted((REPO / "am13e230" / "data" / "logs" / "tb").glob("fft-O3-run*.log"))      # the lab's own read-outs of the AM13E230 (notebook only)
    if am13:
        want = {"q15": 15093, "q31": 27166, "f32": 23353}
        got = [decode(f.read_text(errors="replace")) for f in am13]
        for f, (clk, cyc) in zip(am13, got):
            if clk != 200000000 or {t: cyc.get(t) for t in want} != want:
                print(f"am13e230 {f.name}: decodes to {clk} Hz {cyc}, the stored reports say {want}"); bad += 1
        print(f"am13e230 notebook read-outs: {len(am13)} decoded, q15/q31/f32 cycles {'equal' if not bad else 'see above'} to the EVIDENCE.md reports")
    for n in notes:
        print("NOTE:", n)
    print("OK: every decoded value equals its stored row" if not bad else f"{bad} problem(s)")
    return 1 if bad else 0


def words_text(addr, ws):
    """Memory words in the form OpenOCD prints them (address, then eight words a line), as EVIDENCE.md keeps them."""
    return "\n".join(f"0x{addr + 32 * (i // 8):08x}: " + " ".join(f"{x:08x}" for x in ws[i:i + 8]) + " " for i in range(0, len(ws), 8)) + "\n"


def run(board, d, prefix, runs, wait_ms, probe):
    """Load the image <d>/fft.out <runs> times and read the result. Returns the number of runs that failed."""
    img = d / "fft.out"
    if not img.exists():
        sys.exit(f"no image in {d}: run build_fft.sh {board} first")
    if board == "am13e230":          # frl flash (writes flash) then one OpenOCD session; see the header
        sys.path.insert(0, str(HERE.parent / "am13-run")); import am13run
        mp = d / "fft.map"
        a_log, a_flag = am13run.sym(mp, "tb_log"), am13run.sym(mp, "tb_flag")
        if a_log is None or a_flag is None:
            sys.exit(f"tb_log or tb_flag not found in {mp}: not an FFT image for {board}")
        Path(prefix).parent.mkdir(parents=True, exist_ok=True)
        failed = 0
        for k in range(1, runs + 1):
            fl, lg = am13run.run_and_read(img, mp, am13run.probe(), wait_ms / 1000, [a_flag], [(a_flag, 4), (a_log, TB_LOG_BYTES)], noflash=(k > 1))
            text = lg.split(b"\0", 1)[0].decode(errors="replace").replace("\r", "")
            Path(f"{prefix}.run{k}.txt").write_text(text)
            clock, cyc = decode(text)
            if int.from_bytes(fl[:4], "little") != TB_FLAG_DONE or not cyc or not clock:
                print(f"run {k}: the report is not finished after {wait_ms / 1000:g} s; try a longer wait"); failed += 1; continue
            print(f"R,fft,{board},{d.name}," + ",".join(f"{t}_cycles={c},{t}_ms={c / clock * 1000:.4f}" for t, c in cyc.items() if c) + f",cpu_hz={clock}", flush=True)
        return failed
    if board == "f2800137":          # CCStudio scripting; a flash image erases and writes flash (see the header)
        sys.path.insert(0, str(HERE.parent / "c2000-run")); import c28run
        Path(prefix).parent.mkdir(parents=True, exist_ok=True)
        failed = 0
        for k in range(1, runs + 1):
            text = c28run.run(img, C28_VARS, f"{prefix}.run{k}.raw.txt")
            Path(f"{prefix}.run{k}.txt").write_text(text)
            clock, cyc = decode(text)
            if not c28_magic_ok(text) or not cyc or not clock:
                print(f"run {k}: no finished result in {prefix}.run{k}.txt (debugger output in {prefix}.run{k}.raw.txt)"); failed += 1; continue
            print(f"R,fft,{board},{d.name}," + ",".join(f"{t}_cycles={c},{t}_ms={c / clock * 1000:.4f}" for t, c in cyc.items() if c) + f",cpu_hz={clock}", flush=True)
        return failed
    import labport, toolfind  # noqa: E402
    ticlang = toolfind.find("ticlang")["path"]
    sym = subprocess.run([str(Path(ticlang) / "bin" / "tiarmnm"), str(img)], capture_output=True, text=True).stdout.split("\n")
    addr = {f[-1]: f[0] for f in (line.split() for line in sym) if len(f) == 3}
    var = "tb_log" if board == "mspm33c321a" else "dsp_result"
    if var not in addr or (board == "mspm33c321a" and "tb_flag" not in addr):
        sys.exit(f"symbol {var} not found in {img}: not an FFT image for {board}")
    ccxml = str(labport.ccxml(board, f"tools/frl/ccxml/{board}_xds110.ccxml", serial=probe)) if board != "mspm0l1306" else None
    dslite = toolfind.find("dslite")["exe"] if ccxml else None
    ocd = toolfind.find("openocd") if board != "mspm33c321a" else None
    base = None
    if ocd:
        scripts = ocd.get("scripts")
        base = [ocd["exe"]] + (["-s", scripts] if scripts else []) + ["-f", "interface/xds110.cfg", "-c", f"adapter serial {probe}",
                "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg", "-c", "gdb_port disabled", "-c", "tcl_port disabled",
                "-c", "telnet_port disabled", "-c", "init"]
    Path(prefix).parent.mkdir(parents=True, exist_ok=True)
    failed = 0
    for k in range(1, runs + 1):
        if board == "mspm33c321a":
            if subprocess.run([dslite, "flash", "-c", ccxml, "-e", "-f", "-v", str(img)], capture_output=True).returncode:
                print(f"run {k}: flash failed"); failed += 1; continue
            import time; time.sleep(wait_ms / 1000)               # DSLite leaves the program running after the flash
            with tempfile.TemporaryDirectory() as t:
                def rd(a, n):
                    f = Path(t) / "m.bin"
                    subprocess.run([dslite, "memory", "-c", ccxml, "-r", f"0x{a},{n}", "-s", "8", "-o", str(f)], capture_output=True, text=True)
                    return f.read_bytes() if f.exists() else b""
                flag, log = rd(addr["tb_flag"], 4), rd(addr["tb_log"], TB_LOG_BYTES)
            if int.from_bytes(flag[:4], "little") != TB_FLAG_DONE or not log:
                print(f"run {k}: the report is not finished after {wait_ms / 1000:g} s; try a longer wait"); failed += 1; continue
            text = log.split(b"\0", 1)[0].decode(errors="replace").replace("\r", "")
        else:
            if board == "mspm0l1306":
                steps = ["reset halt", f"program {img} verify", "reset run"]
            else:
                if subprocess.run([dslite, "flash", "-c", ccxml, "-e", "-f", "-v", str(img)], capture_output=True).returncode:
                    print(f"run {k}: flash failed"); failed += 1; continue
                steps = ["reset run"]
            cmd = base + [x for s in steps + [f"sleep {wait_ms}", "halt", f"mdw 0x{addr['dsp_result']} {WORDS}", "shutdown"] for x in ("-c", s)]
            r = subprocess.run(cmd, capture_output=True, text=True)
            text = "".join(l + "\n" for l in (r.stdout + r.stderr).splitlines() if re.match(r"0x[0-9a-fA-F]+:", l))
        Path(f"{prefix}.run{k}.txt").write_text(text)
        clock, cyc = decode(text)
        if not cyc or not clock:
            print(f"run {k}: no result in {prefix}.run{k}.txt; try a longer wait"); failed += 1; continue
        print(f"R,fft,{board},{d.name}," + ",".join(f"{t}_cycles={c},{t}_ms={c / clock * 1000:.4f}" for t, c in cyc.items() if c)
              + f",cpu_hz={clock}", flush=True)
    return failed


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


def report_line(board, name, text):
    """One R line for a captured report (every 256-point test it holds), or the reason it does not decode."""
    clk, cyc = decode(text)
    if not clk or not cyc or any(v is None for v in cyc.values()):
        return "no complete 256-point result" + ("" if clk else " and no clock")
    return "R,fft," + board + "," + name + "," + ",".join(f"{t}_cycles={c},{t}_ms={c / clk * 1000:.4f}" for t, c in sorted(cyc.items())) + f",cpu_hz={clk}"


def run_cc35x1(d, prefix, runs, secs):
    """cc35x1: program with the Toolbox, reset, read the UART (portability/boards/run_cc35x1.sh), decode each report."""
    if not os.environ.get("FRL_PROBE", "").strip():
        sys.exit("FRL_PROBE is not set: give your probe's serial (python3 tools/frl/frl.py detect lists it), as FRL_PROBE=<serial>")
    ts = Path(d) / "ex" / "freertos" / "ticlang" / "toolbox" / "tool_settings.json"
    if not ts.exists():
        sys.exit(f"no {ts}: run build_fft.sh cc35x1 first")
    Path(prefix).parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([str(REPO / "portability" / "boards" / "run_cc35x1.sh"), str(ts.resolve()), prefix, str(runs), str(secs)])
    failed = 0
    for k in range(1, runs + 1):
        f = Path(f"{prefix}.run{k}.txt")
        line = report_line("cc35x1", Path(d).name, f.read_text(errors="replace")) if f.exists() else "no report file"
        print(line if line.startswith("R,") else f"{f}: {line}; run again", flush=True)
        failed += not line.startswith("R,")
    return failed


def main():
    if sys.argv[1:] == ["--check"]:
        sys.exit(check())
    if len(sys.argv) >= 3 and sys.argv[1] == "cc35x1":
        sys.exit(1 if run_cc35x1(sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else "out/run/cc35x1-fft",
                                 int(sys.argv[4]) if len(sys.argv) > 4 else 1, int(float(sys.argv[5])) if len(sys.argv) > 5 else 90) else 0)
    if len(sys.argv) >= 3 and sys.argv[1] in ("cc2755p10", "cc2340r5"):
        b = sys.argv[1]
        sys.exit(1 if run_uart(b, Path(sys.argv[2]), sys.argv[3] if len(sys.argv) > 3 else f"out/run/{b}-fft",
                               int(sys.argv[4]) if len(sys.argv) > 4 else 3, int(float(sys.argv[5])) if len(sys.argv) > 5 else 300) else 0)
    if len(sys.argv) < 3 or sys.argv[1] not in ("mspm0g3519", "mspm0g5187", "mspm0l1306", "mspm33c321a", "f2800137", "am13e230"):
        sys.exit(__doc__)
    probe = os.environ.get("FRL_PROBE", "").strip()           # the one place a probe serial comes from: nothing starts without it
    if not probe:
        sys.exit("FRL_PROBE is not set: give your probe's serial (python3 tools/frl/frl.py detect lists it), as FRL_PROBE=<serial>")
    board, d = sys.argv[1], Path(sys.argv[2])
    prefix = sys.argv[3] if len(sys.argv) > 3 else f"out/run/{board}-fft"
    runs = int(sys.argv[4]) if len(sys.argv) > 4 else 3
    wait_ms = int(float(sys.argv[5]) * 1000) if len(sys.argv) > 5 else 15000
    sys.exit(1 if run(board, d, prefix, runs, wait_ms, probe) else 0)


if __name__ == "__main__":
    main()
