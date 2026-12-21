#!/usr/bin/env python3
"""Room-occupancy model times: decode the stored reports, or run an image on a board you own.

  python3 run_occ.py --check                      no hardware: decode every report in EVIDENCE.md and compare with the stored rows
  FRL_PROBE=<your probe's serial> python3 run_occ.py <board> <build folder> [log prefix] [runs=3] [wait seconds=60]

--check needs only Python 3. For each report block in EVIDENCE.md it takes the cycles of the whole model call (fewest and most over
the 20 test windows), works out the time as cycles / clock, and prints it beside the stored value. It compares with the rows in
data/results/<board>.csv (test ai_occ_latency) when that folder exists in your copy, and with the values written in this file otherwise.
It exits 1 when a value differs by more than half a unit of its last digit, when a report names a different clock from the row, or
when a report does not show 20 of 20 windows with the right class. It also prints a note where a row says more runs than
EVIDENCE.md holds reports.

Running needs a board and a debug probe. <board> is mspm0g3507, mspm0g3519, mspm0g5187, mspm0l1306, mspm0l2228, mspm33c321a, cc2755p10, cc2340r5 or cc35x1 (the last
three are described below); <build folder> is a build_occ.sh folder (out/occ/mspm0g3519/occ_cnn_500, holding occupancy.out). The probe serial is the one
`python3 tools/frl/frl.py detect` lists, and it must be given in FRL_PROBE: this script does not look for one anywhere else, and stops
before it starts any tool if it is missing. Each run loads the image, lets it run for the wait, reads the result block from RAM and
prints one line for each model in the image:
  R,occ,<board>,<image>,<model>_cycles=<n>,<model>_ms=<ms>,cpu_hz=<hz>,class_ok=<k>/20,bad=<n>
and writes the words (MSPM0) or the bytes in hex (MSPM33C321A) to <log prefix>.run<k>.txt. The wait must cover 20 windows times 16
calls of the model: about 1.5 s for occ_cnn_500 on an 80 MHz board, 41 s for occ_cnn_30k, and 94 s for occ_cnn_30k on the 32 MHz
LP-MSPM0L2228 (about 2.3 times the 80 MHz time); pass 120 there. The default of 60 s holds the G3507 image of all four (about 57 s) but not that one. It does not restore the board: put your own firmware back
with frl.

LP-AM13E230 plain-C images (written 2026-12-20; the four -O3 images RAN that day, three runs each; the -Os images were not run): <build folder> is one of
build_occ.sh am13e230's out/am13e230/occ-<model>-<O3|Os>/ folders (occupancy.out, occupancy.map). The NPU and NNC images are not
built here: TI's NNC compiler is not shipped. The first run WRITES FLASH (preflight_image.py, then `frl flash` erases and writes the
main-flash sectors the image covers; the board's own program there is gone and nothing restores it: back up first and restore afterwards
with frl; never stop it while it writes, am13e230/AGENTS.md trap 10); later runs only reset and read. One OpenOCD session per run zeroes
the magic word, resets, waits (default 20 s; the slowest image, occ_cnn_30k at -Os, needs about 10 s), halts and dumps the 44-byte result
struct occ. Needs FRL_PROBE and TI's OpenOCD; read ../am13-run/am13run.py first. Prints the same R,occ line as the other boards.
  FRL_PROBE=<serial> python3 run_occ.py am13e230 out/am13e230/occ-occ_cnn_500-O3 out/run/am13e230-occ500 3 20
--check also decodes the lab's stored AM13E230 read-out (am13e230/data/logs/bench-runs-1.txt, not in this copy) and compares each plain-C
model's fewest-cycles value with the rows occ_cnn_*-c-o3 and -c-os.
cc2755p10 and cc2340r5 (written 2026-12-20): <build folder> is out/occ/<board>/c-O3 (image.hex); the image holds all four models and is
erased, written and started with DSLite <runs> times; the report comes back on the backchannel UART (`R,occ,occ_cnn_*_run,...`, the
lines the stored reports have) and the script prints the same R line per model as above. The wait argument is the capture time-out
(default 300 s here). Nothing is restored: back the board up first with frl and restore it afterwards.
cc35x1 (written 2026-12-20): <build folder> is build_occ.sh's out/occ/cc35x1/occ/O3 (or Os); `FRL_PROBE=<serial> python3 run_occ.py
cc35x1 <folder> [log prefix] [runs=1] [wait seconds=60]` signs nothing (the build did), writes the image into the board's external
flash with the Wi-Fi Toolbox (portability/boards/run_cc35x1.sh; no read-back is possible, so nothing can be restored by this script),
resets the board and reads its UART. The image does not start the radio or join a network. The program prints
`R,<model>,<fewest us>,<most us>,<class_ok of 20>,<bad logits>` (timed by the 1 ms RTOS tick, a loop of 100 ms a vector), printed as
  R,occ,cc35x1,<image>,<model>_us=<fewest>,<model>_ms=<ms>,class_ok=<k>/20,bad=<n>
No report of this board is kept in EVIDENCE.md, so its decoding is checked only against the format in cc35x1/occ/occ_run.c.
RUN on 2026-12-20 on the cc2755p10 and the cc2340r5 (c-O3, three loads each) and the am13e230 (four plain-C -O3 images, three runs each) and the cc35x1 (O3, one run). For the other boards: the run mode has been checked only with stand-ins for the tools (the same dictionaries toolfind and labport
return, and fake subprocess results). Its decoding was checked with --check on the stored reports.
"""
import csv, os, re, statistics, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(REPO / "tools" / "frl"))

MODELS = ["occ_cnn_500", "occ_cnn_2k", "occ_cnn_8k", "occ_cnn_30k"]
MAGIC_C, MAGIC_NPU, MAGIC_CPU = 0x0CC00001, 0x0CC0A0B1, 0x0CC0A001
# (board, row variant): (value as stored, value_hi as stored or "", runs, clock in MHz). Used when data/results is not in your copy.
FALLBACK = {
    ("am13e230", "occ_cnn_2k-nnc-cpu"): ("1.3763", "", 3, 200),
    ("am13e230", "occ_cnn_2k-nnc-npu"): ("0.2051", "", 3, 200),
    ("am13e230", "occ_cnn_30k-nnc-cpu"): ("22.9091", "", 3, 200),
    ("am13e230", "occ_cnn_30k-nnc-npu"): ("9.5348", "", 3, 200),
    ("am13e230", "occ_cnn_500-nnc-cpu"): ("0.4992", "", 3, 200),
    ("am13e230", "occ_cnn_500-nnc-npu"): ("0.1067", "", 3, 200),
    ("am13e230", "occ_cnn_8k-nnc-cpu"): ("5.5441", "", 3, 200),
    ("am13e230", "occ_cnn_8k-nnc-npu"): ("0.6297", "", 3, 200),
    ("am243x", "occ_cnn_2k-c-o3"): ("0.326", "", 3, 800),
    ("am243x", "occ_cnn_30k-c-o3"): ("5.0903", "", 3, 800),
    ("am243x", "occ_cnn_500-c-o3"): ("0.1196", "", 3, 800),
    ("am243x", "occ_cnn_8k-c-o3"): ("1.3686", "", 3, 800),
    ("cc1354p10", "occ_cnn_2k-c-o3"): ("6.224", "", 3, 48),
    ("cc1354p10", "occ_cnn_30k-c-o3"): ("96.441", "", 3, 48),
    ("cc1354p10", "occ_cnn_500-c-o3"): ("2.326", "", 3, 48),
    ("cc1354p10", "occ_cnn_8k-c-o3"): ("25.839", "", 3, 48),
    ("cc2340r5", "occ_cnn_2k-c-o3"): ("16.588", "", 3, 48),
    ("cc2340r5", "occ_cnn_30k-c-o3"): ("228.854", "", 3, 48),
    ("cc2340r5", "occ_cnn_500-c-o3"): ("7.033", "", 3, 48),
    ("cc2340r5", "occ_cnn_8k-c-o3"): ("63.161", "", 3, 48),
    ("cc2755p10", "occ_cnn_2k-c-o3"): ("2.600", "", 3, 96),
    ("cc2755p10", "occ_cnn_30k-c-o3"): ("39.035", "", 3, 96),
    ("cc2755p10", "occ_cnn_500-c-o3"): ("1.011", "", 3, 96),
    ("cc2755p10", "occ_cnn_8k-c-o3"): ("10.543", "", 3, 96),
    ("mspm0g3507", "occ_cnn_2k-c-o3"): ("9.05", "", 1, 80),
    ("mspm0g3507", "occ_cnn_30k-c-o3"): ("129.4", "", 1, 80),
    ("mspm0g3507", "occ_cnn_500-c-o3"): ("4.0", "", 1, 80),
    ("mspm0g3507", "occ_cnn_8k-c-o3"): ("35.27", "", 1, 80),
    ("mspm0g3519", "occ_cnn_2k-c-o3"): ("9.04", "", 1, 80),
    ("mspm0g3519", "occ_cnn_30k-c-o3"): ("129.39", "", 1, 80),
    ("mspm0g3519", "occ_cnn_500-c-o3"): ("3.91", "", 1, 80),
    ("mspm0g3519", "occ_cnn_8k-c-o3"): ("35.27", "", 1, 80),
    ("mspm0g5187", "occ_cnn_2k-c-o3"): ("9.048", "9.095", 1, 80),
    ("mspm0g5187", "occ_cnn_2k-nnc-cpu"): ("11.978", "12.027", 3, 80),
    ("mspm0g5187", "occ_cnn_2k-nnc-npu"): ("1.451", "1.486", 3, 80),
    ("mspm0g5187", "occ_cnn_30k-c-o3"): ("129.400", "129.437", 1, 80),
    ("mspm0g5187", "occ_cnn_30k-nnc-cpu"): ("159.219", "159.248", 3, 80),
    ("mspm0g5187", "occ_cnn_30k-nnc-npu"): ("69.396", "69.437", 3, 80),
    ("mspm0g5187", "occ_cnn_500-c-o3"): ("3.918", "4.021", 1, 80),
    ("mspm0g5187", "occ_cnn_500-nnc-cpu"): ("4.938", "4.969", 3, 80),
    ("mspm0g5187", "occ_cnn_500-nnc-npu"): ("1.292", "1.323", 3, 80),
    ("mspm0g5187", "occ_cnn_8k-c-o3"): ("35.273", "35.331", 1, 80),
    ("mspm0g5187", "occ_cnn_8k-nnc-cpu"): ("45.644", "45.675", 3, 80),
    ("mspm0g5187", "occ_cnn_8k-nnc-npu"): ("2.116", "2.155", 3, 80),
    ("mspm0l1306", "occ_cnn_2k-c-o3"): ("21.9", "22.0", 1, 32),
    ("mspm0l1306", "occ_cnn_500-c-o3"): ("9.3", "9.6", 1, 32),
    ("mspm0l1306", "occ_cnn_8k-c-o3"): ("83.7", "83.8", 1, 32),
    ("mspm0l2228", "occ_cnn_2k-c-o3"): ("21.43", "", 1, 32),
    ("mspm0l2228", "occ_cnn_30k-c-o3"): ("294.47", "", 1, 32),
    ("mspm0l2228", "occ_cnn_500-c-o3"): ("9.44", "", 1, 32),
    ("mspm0l2228", "occ_cnn_8k-c-o3"): ("81.60", "", 1, 32),
}


def words(text):
    """The 8-digit hex words of a report, in order: `0x<address>:` prefixes dropped; one word a line or several a line."""
    out = []
    for line in text.splitlines():
        line = re.sub(r"^\s*0x[0-9a-fA-F]+:", "", line)
        out += [int(x, 16) for x in re.findall(r"\b[0-9a-fA-F]{8}\b", line)]
    return out


def decode_words(text, names, lines_are_runs):
    """[(model or None, fewest cycles, most cycles, clock, windows right, mismatches)] per run from a result block of words."""
    recs = []
    if lines_are_runs:                                   # NPU and NNC CPU images: magic, clock, timer cost, windows right, fewest, most
        for line in text.splitlines():
            w = words(line)
            if len(w) >= 6 and w[0] in (MAGIC_NPU, MAGIC_CPU):
                recs.append([(names[0], w[4], w[5], w[1], w[3], 0)])
        return recs
    w = words(text)
    if len(w) >= 11 and w[0] == MAGIC_C:                 # 3 header words, then 8 per model: bad, class_ok, runq lo/hi, quant lo/hi, run lo/hi
        n = (len(w) - 3) // 8
        recs.append([(names[i] if len(names) == n else names[0], w[3 + 8 * i + 6], w[3 + 8 * i + 7], w[1], w[3 + 8 * i + 1], w[3 + 8 * i]) for i in range(n)])
    return recs


def decode_text(text, names):
    """CC reports, the AM243x log and the AM13E230 decoded lines."""
    recs, clk = [], None
    m = re.search(r"^I,cpu_hz,(\d+)", text, re.M)
    if m:
        clk = int(m.group(1))
    r = []
    for m in re.finditer(r"^R,occ,(occ_cnn_\w+?)_run,(\d+),ok,max=(\d+);.*?class_ok=(\d+)_of_20;bad=(\d+)", text, re.M):
        r.append((m.group(1), int(m.group(2)), int(m.group(3)), clk, int(m.group(4)), int(m.group(5))))
    for m in re.finditer(r"^OCC model=(\w+) class_ok=(\d+)/20 bad=(\d+) overhead=\d+ runq=\d+\.\.\d+ quant=\d+\.\.\d+ run=(\d+)\.\.(\d+)", text, re.M):
        r.append((m.group(1), int(m.group(4)), int(m.group(5)), clk, int(m.group(2)), int(m.group(3))))
    if r:
        recs.append(r)
    for m in re.finditer(r"^occ_cnn_\w+-(?:npu|soft) run\d+ magic \w+ clk (\d+) class_ok (\d+)/20 min (\d+) \(.*?\) max (\d+)", text, re.M):
        recs.append([(names[0], int(m.group(3)), int(m.group(4)), int(m.group(1)), int(m.group(2)), 0)])
    return recs


def blocks(text):
    """EVIDENCE.md: [(board, row variant, label, report text)] from the '### <board>, <variant>, <label>' headings and the fenced block under each."""
    return [(m.group(1), m.group(2), m.group(3), m.group(4)) for m in
            re.finditer(r"^### ([^,\n]+), ([^,\n]+), ([^\n]+)\n.*?\n```\n(.*?)\n```", text, re.M | re.S)]


def stored(board, variant):
    """(value, value_hi, runs, clock MHz, where from): the row in data/results/<board>.csv when this copy has it, else FALLBACK."""
    f = REPO / "data" / "results" / f"{board}.csv"
    if f.exists():
        for r in csv.DictReader(open(f, encoding="utf-8")):
            if r["test"] == "ai_occ_latency" and r["variant"] == variant and r["status"] == "measured":
                return r["value"], r["value_hi"], int(r["runs"] or 0), float(r["clock_mhz"] or 0), "row in data/results"
    v = FALLBACK[(board, variant)]
    return v[0], v[1], v[2], v[3], "value in this script"


def agrees(ms, written):
    d = len(written.split(".")[1]) if "." in written else 0
    return abs(ms - float(written)) <= 0.5 * 10 ** -d + 1e-12


def check():
    ev = blocks((HERE / "EVIDENCE.md").read_text(encoding="utf-8"))
    runs = {}                                                    # (board, row variant) -> [(fewest, most, clock, ok, bad)] in report order
    for board, variant, label, text in ev:
        if label == "compile log":
            continue
        model_in_name = re.match(r"(occ_cnn_\w+?)-", variant).group(1)
        names = MODELS if model_in_name == "occ_cnn_all" else [model_in_name]
        suffix = variant[len(model_in_name) + 1:]
        lines_are_runs = suffix in ("nnc-cpu", "nnc-npu") and board == "mspm0g5187"
        got = decode_words(text, names, lines_are_runs) or decode_text(text, names)
        if not got:
            print(f"{board:12s} {variant:22s} {label:12s} no report decoded"); sys.exit(1)
        for rec in got:
            for (model, lo, hi, clk, ok, bad) in rec:
                runs.setdefault((board, f"{model}-{suffix}"), []).append((lo, hi, clk, ok, bad))
    problems, notes = 0, []
    print(f"{'board':12s} {'row variant':24s} {'cycles, each report':34s} {'median ms':>10s} {'stored':>8s} {'most ms':>8s} {'stored':>7s}  from")
    for (board, variant), rs in sorted(runs.items()):
        want, want_hi, nruns, mhz, src = stored(board, variant)
        clks = {c for _, _, c, _, _ in rs if c}
        hz = clks.pop() if len(clks) == 1 and clks else int(mhz * 1e6)
        if clks:
            print(f"{board:12s} {variant:24s} the reports name different clocks: {clks}"); problems += 1; continue
        if mhz and hz != int(mhz * 1e6):
            print(f"{board:12s} {variant:24s} the report says {hz} Hz, the row says {mhz:g} MHz"); problems += 1
        if any(ok != 20 or bad for _, _, _, ok, bad in rs):
            print(f"{board:12s} {variant:24s} a report does not show 20 of 20 windows right"); problems += 1
        ms = statistics.median(lo for lo, _, _, _, _ in rs) / hz * 1000.0
        ms_hi = statistics.median(hi for _, hi, _, _, _ in rs) / hz * 1000.0
        good = agrees(ms, want) and (not want_hi or agrees(ms_hi, want_hi))
        problems += not good
        print(f"{board:12s} {variant:24s} {' '.join(str(lo) for lo, _, _, _, _ in rs):34s} {ms:10.4f} {want:>8s} {ms_hi:8.3f} {want_hi or '-':>7s}  {src}  {'OK' if good else 'DIFFERENT'}")
        if len(rs) != nruns:
            notes.append(f"{board} {variant}: the row says {nruns} run(s), EVIDENCE.md holds {len(rs)} report(s)")
    for n in notes:
        print("NOTE:", n)
    problems += check_am13()
    print("OK: every decoded value equals its stored row" if not problems else f"{problems} problem(s)")
    return 1 if problems else 0


def am13_log_blocks(path):
    """The lab's AM13E230 read-out (bench-runs-1.txt): [(model, opt, address, 11 result words)] from '== occ <model> <opt>' and 'occ @addr: hex'."""
    out = []
    for blk in re.split(r"^== ", Path(path).read_text(), flags=re.M)[1:]:
        h = re.match(r"occ (occ_cnn_\w+) (O\w+)", blk)
        m = re.search(r"^occ @0x([0-9a-f]+): ([0-9a-f]+)\s*$", blk, re.M)
        if h and m:
            b = bytes.fromhex(m.group(2))
            out.append((h.group(1), h.group(2).lower(), int(m.group(1), 16), [int.from_bytes(b[i:i + 4], "little") for i in range(0, 44, 4)]))
    return out


def check_am13():
    """No hardware: decode the stored AM13E230 plain-C read-out with decode_words() and compare with the rows. Returns the problem count."""
    log = REPO / "am13e230" / "data" / "logs" / "bench-runs-1.txt"
    if not log.exists():
        print("am13e230 plain C: no am13e230/data/logs/bench-runs-1.txt in this copy, nothing to decode")
        return 0
    problems, seen = 0, 0
    for model, opt, addr, ws in am13_log_blocks(log):
        got = decode_words(words_text(addr, ws), [model], False)
        if not got:
            print(f"am13e230 {model}-c-{opt}: no finished result in the stored read-out"); problems += 1; continue
        (_, lo, hi, clk, ok, bad), = got[0]
        variant = f"{model}-c-{opt}"
        want, _, nruns, mhz, src = stored("am13e230", variant) if (REPO / "data" / "results" / "am13e230.csv").exists() else (None,) * 5
        ms = lo / clk * 1000.0
        good = want is not None and agrees(ms, want) and ok == 20 and not bad and clk == int(mhz * 1e6)
        seen += 1
        problems += not good
        print(f"am13e230 {variant:20s} {lo:9d} cycles {ms:8.4f} ms row {want if want is not None else '-':>7}  class_ok {ok}/20 bad {bad}  {'OK' if good else 'DIFFERENT'}")
    return problems + (seen != 8)


def words_text(addr, ws):
    """Memory words in the form OpenOCD prints them (address, then eight words a line), as EVIDENCE.md keeps them."""
    return "\n".join(f"0x{addr + 32 * (i // 8):08x}: " + " ".join(f"{x:08x}" for x in ws[i:i + 8]) + " " for i in range(0, len(ws), 8)) + "\n"


DSLITE_BOARDS = ("mspm0g3519", "mspm0g5187", "mspm0l2228", "mspm33c321a")        # loaded with DSLite; G3507 and L1306 with OpenOCD


def run(board, d, prefix, runs, wait_ms, probe):
    """Load the image <d>/occupancy.out <runs> times and read the result. Returns the number of runs that failed."""
    import labport, toolfind  # noqa: E402
    img = d / "occupancy.out"
    if not img.exists():
        sys.exit(f"no image in {d}: run build_occ.sh {board} first")
    if board == "am13e230":          # frl flash (writes flash) then one OpenOCD session; see the header
        sys.path.insert(0, str(HERE.parent / "am13-run")); import am13run
        mp = d / "occupancy.map"
        a_occ = am13run.sym(mp, "occ")
        m = re.search(r"(occ_cnn_\w+?)-O\w+$", d.name)
        if a_occ is None or not m:
            sys.exit(f"symbol occ not found in {mp}, or {d.name} is not an occ-<model>-<opt> folder: not an occupancy image for {board}")
        Path(prefix).parent.mkdir(parents=True, exist_ok=True)
        failed = 0
        for k in range(1, runs + 1):
            (raw,) = am13run.run_and_read(img, mp, am13run.probe(), wait_ms / 1000, [a_occ], [(a_occ, 44)], noflash=(k > 1))
            ws = [int.from_bytes(raw[i:i + 4], "little") for i in range(0, 44, 4)]
            text = words_text(a_occ, ws)
            Path(f"{prefix}.run{k}.txt").write_text(text)
            got = decode_words(text, [m.group(1)], False)
            if not got:
                print(f"run {k}: no finished result in {prefix}.run{k}.txt; try a longer wait"); failed += 1; continue
            for (model, lo, hi, clk, ok, bad) in got[0]:
                print(f"R,occ,{board},{d.name},{model}_cycles={lo},{model}_ms={lo / clk * 1000:.4f},cpu_hz={clk},class_ok={ok}/20,bad={bad}", flush=True)
                failed += (ok != 20 or bad != 0)
        return failed
    ticlang = toolfind.find("ticlang")["path"]
    sym = subprocess.run([str(Path(ticlang) / "bin" / "tiarmnm"), str(img)], capture_output=True, text=True).stdout.split("\n")
    addr = {f[-1]: f[0] for f in (line.split() for line in sym) if len(f) == 3}
    if "occ" not in addr:
        sys.exit(f"symbol occ not found in {img}: not an occupancy image for {board}")
    nmodels = 4 if d.name == "all" else 1
    names = MODELS if nmodels == 4 else [d.name]
    nwords = 3 + 8 * nmodels
    ccxml = str(labport.ccxml(board, f"tools/frl/ccxml/{board}_xds110.ccxml", serial=probe)) if board in DSLITE_BOARDS else None
    dslite = toolfind.find("dslite")["exe"] if ccxml else None
    base = None
    if board != "mspm33c321a":
        ocd = toolfind.find("openocd")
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
                f = Path(t) / "m.bin"
                subprocess.run([dslite, "memory", "-c", ccxml, "-r", f"0x{addr['occ']},{4 * nwords}", "-s", "8", "-o", str(f)], capture_output=True, text=True)
                raw = f.read_bytes() if f.exists() else b""
            ws = [int.from_bytes(raw[i:i + 4], "little") for i in range(0, len(raw) - 3, 4)]
            text = words_text(int(addr["occ"], 16), ws) if ws else ""
        else:
            if board in DSLITE_BOARDS:
                if subprocess.run([dslite, "flash", "-c", ccxml, "-e", "-f", "-v", str(img)], capture_output=True).returncode:
                    print(f"run {k}: flash failed"); failed += 1; continue
                steps = ["reset run"]
            else:
                steps = ["reset halt", f"program {img} verify", "reset run"]
            cmd = base + [x for s in steps + [f"sleep {wait_ms}", "halt", f"mdw 0x{addr['occ']} {nwords}", "shutdown"] for x in ("-c", s)]
            r = subprocess.run(cmd, capture_output=True, text=True)
            text = "".join(l + "\n" for l in (r.stdout + r.stderr).splitlines() if re.match(r"0x[0-9a-fA-F]+:", l))
        Path(f"{prefix}.run{k}.txt").write_text(text)
        got = decode_words(text, names, False)
        if not got:
            print(f"run {k}: no finished result in {prefix}.run{k}.txt; try a longer wait"); failed += 1; continue
        for (model, lo, hi, clk, ok, bad) in got[0]:
            print(f"R,occ,{board},{d.name},{model}_cycles={lo},{model}_ms={lo / clk * 1000:.4f},cpu_hz={clk},class_ok={ok}/20,bad={bad}", flush=True)
            failed += (ok != 20 or bad != 0)
    return failed


def decode_cc35x1(text):
    """[(model, fewest us, most us, windows right, mismatches)] from the cc35x1 occupancy program's `R,<model>,<min us>,<max us>,<ok>,<bad>` lines."""
    return [(m.group(1), int(m.group(2)), int(m.group(3)), int(m.group(4)), int(m.group(5))) for m in
            re.finditer(r"^R,(occ_cnn_\w+?),(\d+),(\d+),(\d+),(\d+)\s*$", text, re.M)]


def lines_uart(board, name, text):
    """The R lines for a captured report of cc2755p10 or cc2340r5 (all four models), or a reason string if it does not decode."""
    got = decode_text(text, MODELS)
    if not got or not got[0] or not all(c for (_, _, _, c, _, _) in got[0]):
        return "no complete report"
    out = []
    for (model, lo, hi, clk, ok, bad) in got[0]:
        out.append(f"R,occ,{board},{name},{model}_cycles={lo},{model}_ms={lo / clk * 1000:.4f},cpu_hz={clk},class_ok={ok}/20,bad={bad}")
    return out


def lines_cc35x1(board, name, text):
    got = decode_cc35x1(text)
    if len(got) < 4 or "BENCH DONE" not in text:
        return "no complete report"
    return [f"R,occ,{board},{name},{m}_us={lo},{m}_ms={lo / 1000:.3f},class_ok={ok}/20,bad={bad}" for (m, lo, hi, ok, bad) in got[:4]]


def run_serial(board, d, prefix, runs, limit):
    """cc2755p10, cc2340r5 (DSLite + UART) and cc35x1 (Toolbox + UART). Returns the number of runs that failed."""
    if board == "cc35x1":
        if not os.environ.get("FRL_PROBE", "").strip():
            sys.exit("FRL_PROBE is not set: give your probe's serial (python3 tools/frl/frl.py detect lists it), as FRL_PROBE=<serial>")
        ts = Path(d) / "freertos" / "ticlang" / "toolbox" / "tool_settings.json"
        if not ts.exists():
            sys.exit(f"no {ts}: run build_occ.sh cc35x1 first")
        Path(prefix).parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(REPO / "portability" / "boards" / "run_cc35x1.sh"), str(ts.resolve()), prefix, str(runs), str(limit)])
        files, conv = [Path(f"{prefix}.run{k}.txt") for k in range(1, runs + 1)], lines_cc35x1
    else:
        sys.path.insert(0, str(REPO / "portability" / "boards"))
        import cc_uart  # noqa: E402
        files, conv = cc_uart.run(board, d, prefix, runs, limit), lines_uart
    failed = runs - len(files)
    for f in files:
        r = conv(board, Path(d).name, f.read_text(errors="replace")) if f.exists() else "no report file"
        if isinstance(r, str):
            print(f"{f}: {r}; run again", flush=True); failed += 1; continue
        for line in r:
            print(line, flush=True)
        failed += any("bad=0" not in l or "class_ok=20/20" not in l for l in r)
    return failed


def main():
    if sys.argv[1:] == ["--check"]:
        sys.exit(check())
    if len(sys.argv) >= 3 and sys.argv[1] in ("cc2755p10", "cc2340r5", "cc35x1"):
        b = sys.argv[1]
        sys.exit(1 if run_serial(b, Path(sys.argv[2]), sys.argv[3] if len(sys.argv) > 3 else f"out/run/{b}-occ",
                                 int(sys.argv[4]) if len(sys.argv) > 4 else (1 if b == "cc35x1" else 3),
                                 int(float(sys.argv[5])) if len(sys.argv) > 5 else (60 if b == "cc35x1" else 300)) else 0)
    if len(sys.argv) < 3 or sys.argv[1] not in ("mspm0g3507", "mspm0g3519", "mspm0g5187", "mspm0l1306", "mspm0l2228", "mspm33c321a", "am13e230"):
        sys.exit(__doc__)
    probe = os.environ.get("FRL_PROBE", "").strip()           # the one place a probe serial comes from: nothing starts without it
    if not probe:
        sys.exit("FRL_PROBE is not set: give your probe's serial (python3 tools/frl/frl.py detect lists it), as FRL_PROBE=<serial>")
    board, d = sys.argv[1], Path(sys.argv[2])
    prefix = sys.argv[3] if len(sys.argv) > 3 else f"out/run/{board}-occ"
    runs = int(sys.argv[4]) if len(sys.argv) > 4 else 3
    wait_ms = int(float(sys.argv[5]) * 1000) if len(sys.argv) > 5 else (20000 if board == "am13e230" else 60000)
    sys.exit(1 if run(board, d, prefix, runs, wait_ms, probe) else 0)


if __name__ == "__main__":
    main()
