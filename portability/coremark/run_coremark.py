#!/usr/bin/env python3
"""Load a CoreMark image on a board you own, let it finish, and read the result from RAM.

  FRL_PROBE=<your probe's serial> python3 run_coremark.py <board> <build folder> [log prefix] [runs=3]

<board> is mspm0g3519, mspm0g5187 or mspm33c321a (for cc2755p10 and cc2340r5 see below). <build folder> is one of build_coremark.sh's build-<opt>-<clk> folders (it holds
coremark.out and coremark.map). The probe serial is the one `python3 tools/frl/frl.py detect` lists.
Each run loads the image, waits for the program to set its done word (up to 90 seconds; the 80 MHz run takes 16.4 s, the 160 MHz run
16.5 s), reads cm_result (and, on the MSPM0 boards, SYSCTL MCLKCFG) and cm_log from RAM, and prints one line:
  R,coremark,<board>,<build>,score=<iterations a second>,per_mhz=<per megahertz>,seconds=<timed seconds>,flashwait=<field>,valid=<True|False>,crcfinal=<hex>
The score is iterations x clock / cycles counted on the chip. `seconds` is the cycle count over the clock; CoreMark's rules ask for at
least 10. `valid` is True only when the board's own log says "Correct operation validated". Each run's report goes to
<log prefix>.run<k>.txt (default out/run/<board>-coremark.run<k>.txt) and that file is what EVIDENCE.md shows.
How the image is loaded: the G5187 and the MSPM33C321A with DSLite (target file from tools/frl/ccxml), the G3519 with OpenOCD `program`
(the stored runs did the same). RAM is read with OpenOCD on the MSPM0 boards and with DSLite `memory` on the MSPM33C321A.
It does not restore the board: put your own firmware back with frl.
cc2755p10 and cc2340r5 (written 2026-12-20): `FRL_PROBE=<serial> python3 run_coremark.py <board> <O3|Oz> [log prefix] [runs=3]`. The second
argument is the level, not a folder: each run calls <board>/baremetal/run.sh, which builds the image again, erases the board's flash,
writes the image, starts it with UniFlash's DSLite and captures the report from the backchannel UART (up to 5 minutes a run; the
-O3 run is 11.7 s on the CC2755P10 and 18.0 s on the CC2340R5, plus the load). The script prints one line per run, from the report's
own text (iterations x clock / the ticks the program counted):
  R,coremark,<board>,<level>,score=<n>,per_mhz=<n>,seconds=<n>,flashwait=<VIMS field>,valid=<True|False>,crcfinal=<hex>
The reports go to <log prefix>.run<k>.txt. Nothing restores the board: back it up first with frl and restore it after.
`python3 run_coremark.py --check` (no file) decodes the CC reports in EVIDENCE.md and compares them with the rows; `--check <file>`
reads one report, MCU or serial text.

LP-AM13E230 (written 2026-12-20; RUN that day, -O3, three runs): <build folder> is one of build_coremark.sh am13e230's
out/am13e230/coremark-<opt> folders (coremark.out, coremark.map). The first run WRITES FLASH: preflight_image.py, then `frl flash`
erase and write the main-flash sectors the image covers (the board's own program there is gone, nothing restores it: back up first
and restore afterwards with frl); later runs only reset and read. One OpenOCD session per run zeroes cm_result, resets, waits (40 s;
the run takes about 19 s), halts, and dumps cm_result and cm_log from RAM. Needs FRL_PROBE and TI's OpenOCD; see
../am13-run/am13run.py for what to read before running. `python3 run_coremark.py --check` (no file) decodes the lab's stored AM13E230
reports (am13e230/data/logs/coremark-*.txt, not in this copy) with this script's own decoder and compares them with the rows.
  FRL_PROBE=<serial> python3 run_coremark.py am13e230 out/am13e230/coremark-O3 out/run/am13e230-coremark
RUN on 2026-12-20 on the cc2755p10 (-O3), the cc2340r5 (-O3), the am13e230 (-O3), the mspm33c321a (-O3, 160 MHz) and the mspm0g5187 (-O3, 80 MHz), three runs each. For mspm0g3519: NOT RUN FROM THIS COPY since the probe and tool lookup were added; for it the decoding of the
RAM words was checked on stored reports only (`python3 run_coremark.py --check <report file>`).
"""
import os, re, subprocess, sys, tempfile, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(REPO / "tools" / "frl"))

# flash tool, words in cm_result, whether MCLKCFG is read
BOARDS = {"mspm0g3519": ("openocd", 5, True), "mspm0g5187": ("dslite", 5, True), "mspm33c321a": ("dslite", 4, False), "am13e230": ("ocd-am13", 4, False)}
MAGIC = 0xC0DE0001


def sym(mapfile, name):
    m = re.search(r"^\s*([0-9a-f]{8})\s+%s\s*$" % re.escape(name), Path(mapfile).read_text(), re.M)
    return int(m.group(1), 16) if m else None


def score(board, words, mclk, log):
    """Decode a finished run: words = cm_result, mclk = the MCLKCFG word or None, log = the board's text. None if the program has not finished."""
    if len(words) < BOARDS[board][1] or words[0] != MAGIC:
        return None
    clk = words[1]
    lo, hi = (words[3], words[4]) if BOARDS[board][1] == 5 else (words[2], words[3])
    ticks = lo + (hi << 32)
    it = int(re.search(r"Iterations\s*:\s*(\d+)", log).group(1))
    crc = re.search(r"crcfinal\s*:\s*(0x\w+)", log)
    s = it * clk / ticks
    return dict(score=s, per_mhz=s / (clk / 1e6), seconds=ticks / clk, clk=clk, ticks=ticks, iters=it, crcfinal=crc.group(1) if crc else "?",
                flashwait=(mclk >> 8) & 15 if mclk is not None else "n/a", valid="Correct operation validated" in log)


def line(board, build, r):
    return (f"R,coremark,{board},{build},score={r['score']:.2f},per_mhz={r['per_mhz']:.3f},seconds={r['seconds']:.1f},"
            f"flashwait={r['flashwait']},valid={r['valid']},crcfinal={r['crcfinal']}")


def parse_report(text):
    """A report file as written by this script (or EVIDENCE.md's blocks): words and log text."""
    w = {}
    for k in ("cm_result", "mclkcfg"):
        m = re.search(r"^%s:\s*((?:[0-9a-f]{8}\s*)+)$" % k, text, re.M)
        w[k] = [int(x, 16) for x in m.group(1).split()] if m else []
    return w["cm_result"], (w["mclkcfg"][0] if w["mclkcfg"] else None), text


def score_serial(text):
    """A CC board's serial report (bare-metal run.sh): the same fields as score(), from the text. None if the run did not finish.
    Score = iterations x clock / ticks counted on the chip; the clock is the report's `I,cpu_hz` line."""
    clk = re.search(r"^I,cpu_hz,(\d+)", text, re.M)
    ticks = re.search(r"Total ticks\s*:\s*(\d+)", text)
    it = re.search(r"Iterations\s*:\s*(\d+)", text)
    if not (clk and ticks and it):
        return None
    clk, ticks, it = int(clk.group(1)), int(ticks.group(1)), int(it.group(1))
    crc = re.search(r"crcfinal\s*:\s*(0x\w+)", text)
    fw = re.search(r"^I,vims_flws1t,(\d+)", text, re.M)
    s = it * clk / ticks
    return dict(score=s, per_mhz=s / (clk / 1e6), seconds=ticks / clk, clk=clk, ticks=ticks, iters=it, crcfinal=crc.group(1) if crc else "?",
                flashwait=int(fw.group(1)) if fw else "n/a", valid="Correct operation validated" in text)


def serial_blocks(evidence):
    """EVIDENCE.md: [(heading, report text)] for the CC boards' fenced blocks (the blocks that start with an `I,board,` line)."""
    return [(m.group(1), m.group(2)) for m in re.finditer(r"^### ([^\n]+)\n\n```\n(I,board,.*?)\n```", evidence, re.M | re.S)]


def check_evidence():
    """No hardware: decode every CC report in EVIDENCE.md and compare the iterations a second with the stored rows. Returns the exit code."""
    import csv
    bad = 0
    for head, text in serial_blocks((HERE / "EVIDENCE.md").read_text(encoding="utf-8")):
        r = score_serial(text)
        stated = re.search(r"Iterations/Sec\s*:\s*([\d.]+)", text)
        if r is None or stated is None:
            print(f"{head}: no finished run"); bad += 1; continue
        ok = abs(r["score"] - float(stated.group(1))) < 0.01 and r["valid"]
        print(f"{head}: decoded {r['score']:.2f}, the report says {stated.group(1)}, valid={r['valid']}  {'OK' if ok else 'DIFFERENT'}")
        bad += not ok
    f = REPO / "data" / "results"
    for b, want in (("cc2755p10", 426.31), ("cc2340r5", 111.09)):
        if (f / f"{b}.csv").exists():
            rows = [r for r in csv.DictReader(open(f / f"{b}.csv", encoding="utf-8")) if r["test"] == "coremark" and r["variant"] == "ticlang-bare-o3" and r["status"] == "measured"]
            want = float(rows[0]["value"]) if rows else want
        got = [score_serial(t)["score"] for h, t in serial_blocks((HERE / "EVIDENCE.md").read_text(encoding="utf-8")) if b.upper() in h.upper().replace("-", "")]
        med = sorted(got)[len(got) // 2] if got else None
        good = med is not None and abs(round(med, 2) - want) <= 0.005
        print(f"{b}: median of {len(got)} report(s) {med if med is None else round(med, 2)}, row {want}  {'OK' if good else 'DIFFERENT'}"); bad += not good
    print("OK: every decoded value equals its stored row" if not bad else f"{bad} problem(s)")
    return 1 if bad else 0


def run_serial(board, level, prefix, runs):
    """cc2755p10 and cc2340r5: <board>/baremetal/run.sh <level> each run (builds, erases, writes, starts, captures). Returns the failures."""
    if level not in ("O3", "Oz"):
        sys.exit("level must be O3 or Oz")
    if not os.environ.get("FRL_PROBE", "").strip():
        sys.exit("FRL_PROBE is not set: give your probe's serial (python3 tools/frl/frl.py detect lists it), as FRL_PROBE=<serial>")
    Path(prefix).parent.mkdir(parents=True, exist_ok=True)
    failed = 0
    for k in range(1, runs + 1):
        res = Path(f"{prefix}.run{k}.dir").resolve()
        subprocess.run([str(REPO / board / "baremetal" / "run.sh"), level], env={**os.environ, "CM_RESULTS": str(res), "RUN": str(Path(prefix).resolve().parent / f"{board}-build")})
        f = res / f"run-{level}.txt"
        r = score_serial(f.read_text(errors="replace")) if f.exists() else None
        if r is None:
            print(f"run {k}: no finished report in {f}"); failed += 1; continue
        print(line(board, level, r), flush=True)
        failed += not r["valid"]
    return failed


def am13_logs(path):
    """The lab's AM13E230 read-outs (am13e230/data/logs/coremark-*.txt): [(heading, cm_result words, cm_log text)]. cm_result is printed as bytes."""
    out = []
    for blk in re.split(r"^== ", Path(path).read_text(), flags=re.M)[1:]:
        m = re.search(r"^cm_result @0x[0-9a-f]+: ([0-9a-f]+)\s*$", blk, re.M)
        lg = re.search(r"^cm_log @0x[0-9a-f]+:\n(.*)", blk, re.M | re.S)
        if m:
            b = bytes.fromhex(m.group(1))
            out.append((blk.splitlines()[0].strip(), [int.from_bytes(b[i:i + 4], "little") for i in range(0, len(b) - 3, 4)][:4], lg.group(1) if lg else ""))
    return out


def check_am13():
    """No hardware: decode the stored AM13E230 reports with score() and compare with the rows (data/results/am13e230.csv, test coremark)."""
    import csv, statistics
    root = Path(__file__).resolve().parents[2]
    rows = {}
    f = root / "data" / "results" / "am13e230.csv"
    if f.exists():
        rows = {r["variant"]: float(r["value"]) for r in csv.DictReader(open(f, encoding="utf-8")) if r["test"] == "coremark" and r["status"] == "measured"}
    want = {"os": 477.069, "oz": 438.053, "o2": 612.665, "o3": 872.431}
    want.update({k.replace("ticlang-bare-", ""): v for k, v in rows.items() if k.startswith("ticlang-bare-o") and "mhz" not in k})
    logs = [root / "am13e230" / "data" / "logs" / n for n in ("coremark-runs.txt", "coremark-o2.txt")]
    got = {}
    for lf in logs:
        if lf.exists():
            for head, words, log in am13_logs(lf):
                m = re.match(r"ours (O\w)$", head)
                if m and log:
                    r = score("am13e230", words, None, log)
                    if r:
                        got.setdefault(m.group(1).lower(), []).append(r)
    first = root / "am13e230" / "data" / "logs" / "coremark-first-runs.txt"   # O3: the words only (no log kept); 9,000 iterations from the build
    if first.exists():
        for head, words, log in am13_logs(first):
            if head.startswith("ours O3") and words[0] == MAGIC:
                got.setdefault("o3", []).append(dict(score=9000 * words[1] / (words[2] + (words[3] << 32)), valid=None))
    bad = 0
    for k in ("o3", "o2", "os", "oz"):
        rs = got.get(k, [])
        if not rs:
            print(f"am13e230 -{k.upper()}: no stored report found in this copy"); bad += 1; continue
        med = statistics.median(r["score"] for r in rs)
        ok = abs(round(med, 3) - want[k]) <= 0.0005 + 1e-9
        valid = "valid" if all(r["valid"] for r in rs) else ("validity not checked: the log of these words was not kept" if rs[0]["valid"] is None else "NOT VALID")
        print(f"am13e230 -{k.upper()}: {len(rs)} report(s), median {med:.3f} per second, row {want[k]:.3f}, {valid}  {'OK' if ok else 'DIFFERENT'}")
        bad += (not ok) or valid == "NOT VALID"
    print("OK: every stored AM13E230 report decodes to its row" if not bad else f"{bad} problem(s)")
    return 1 if bad else 0


def main():
    if sys.argv[1:] == ["--check"]:
        a, b = check_evidence(), check_am13()
        sys.exit(1 if (a or b) else 0)
    if len(sys.argv) >= 3 and sys.argv[1] in ("cc2755p10", "cc2340r5"):
        sys.exit(1 if run_serial(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else f"out/run/{sys.argv[1]}-coremark",
                                 int(sys.argv[4]) if len(sys.argv) > 4 else 3) else 0)
    if len(sys.argv) == 3 and sys.argv[1] == "--check":
        text = Path(sys.argv[2]).read_text()
        if text.lstrip().startswith("I,board,"):
            board = re.search(r"^I,board,lp_(?:em_)?(\w+?)(?:_1)?$", text, re.M).group(1)
            r = score_serial(text)
            print(line(board, Path(sys.argv[2]).name, r) if r else "no finished run in this report")
            return
        board = re.search(r"^board:\s*(\w+)", text, re.M).group(1)
        words, mclk, log = parse_report(text)
        r = score(board, words, mclk, log)
        print(line(board, Path(sys.argv[2]).name, r) if r else "no finished run in this report")
        return
    if len(sys.argv) < 3 or sys.argv[1] not in BOARDS:
        sys.exit(__doc__)
    import labport, toolfind  # noqa: E402
    board, d = sys.argv[1], Path(sys.argv[2])
    prefix = sys.argv[3] if len(sys.argv) > 3 else f"out/run/{board}-coremark"
    runs = int(sys.argv[4]) if len(sys.argv) > 4 else 3
    img, mp = d / "coremark.out", d / "coremark.map"
    if not img.exists() or not mp.exists():
        sys.exit(f"no {img} or {mp}: run build_coremark.sh {board} first")
    a_res, a_log = sym(mp, "cm_result"), sym(mp, "cm_log")
    if a_res is None or a_log is None:
        sys.exit("cm_result or cm_log not found in the map")
    flasher, nwords, has_mclk = BOARDS[board]
    if board == "am13e230":          # frl flash (writes flash) then one OpenOCD session; see the header
        sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "am13-run")); import am13run
        serial = am13run.probe()
        Path(prefix).parent.mkdir(parents=True, exist_ok=True)
        for k in range(1, runs + 1):
            rw, lg = am13run.run_and_read(img, mp, serial, 40, [a_res], [(a_res, 4 * nwords), (a_log, 1024)], noflash=(k > 1))
            words = [int.from_bytes(rw[i:i + 4], "little") for i in range(0, len(rw) - 3, 4)]
            log = lg.split(b"\0")[0].decode("latin1")
            Path(f"{prefix}.run{k}.txt").write_text("\n".join([f"board: {board}", f"build: {d.name}", "cm_result: " + " ".join(f"{w:08x}" for w in words), log]) + "\n")
            r = score(board, words, None, log) if log else None
            if r is None:
                print(f"run {k}: no finished report in {prefix}.run{k}.txt (the program had not finished; try again)"); continue
            print(line(board, d.name, r), flush=True)
        return
    probe = labport.probe(board, required=True)
    ccxml = str(labport.ccxml(board, f"tools/frl/ccxml/{board}_xds110.ccxml"))
    dslite = toolfind.find("dslite")["exe"]
    Path(prefix).parent.mkdir(parents=True, exist_ok=True)
    if board != "mspm33c321a":
        ocd = toolfind.find("openocd")
        scripts = ocd.get("scripts")
        base = [ocd["exe"]] + (["-s", scripts] if scripts else []) + ["-f", "interface/xds110.cfg", "-c", f"adapter serial {probe}",
                "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg", "-c", "gdb_port disabled", "-c", "tcl_port disabled", "-c", "telnet_port disabled", "-c", "init"]

        def ocd_run(steps):
            p = subprocess.run(base + [x for s in steps + ["shutdown"] for x in ("-c", s)], capture_output=True, text=True)
            return p.stdout + p.stderr          # OpenOCD prints mdw words on stderr

    def dsl_read(addr, n):
        with tempfile.NamedTemporaryFile(suffix=".bin") as f:
            subprocess.run([dslite, "memory", "-c", ccxml, "-r", f"0x{addr:x},{n}", "-s", "8", "-o", f.name], capture_output=True, text=True)
            return Path(f.name).read_bytes()

    for k in range(1, runs + 1):
        if board == "mspm0g3519":
            ok = "Verified OK" in ocd_run(["reset halt", f"program {img} verify"])
        else:
            ok = subprocess.run([dslite, "flash", "-c", ccxml, "-e", "-f", "-v", str(img)], capture_output=True).returncode == 0
        if not ok:
            print(f"run {k}: flash failed"); continue
        if board == "mspm33c321a":
            # DSLite leaves the program running after the flash; poll the done word every 3 s
            end = time.time() + 90; words = []
            while time.time() < end:
                time.sleep(3)
                b = dsl_read(a_res, 4 * nwords)
                words = [int.from_bytes(b[i:i + 4], "little") for i in range(0, len(b) - 3, 4)]
                if words and words[0] == MAGIC:
                    break
            log = dsl_read(a_log, 1024).split(b"\0")[0].decode("latin1"); mclk = None
        else:
            out = ocd_run(["reset halt", "resume", "sleep 40000", "halt", f"mdw 0x{a_res:x} {nwords}", "mdw 0x400b0104 1", f"dump_image {prefix}.log.bin 0x{a_log:x} 1024"])
            m = re.findall(r"^0x[0-9a-f]+:\s+((?:[0-9a-f]{8}\s*)+)$", out, re.M)
            words = [int(x, 16) for x in m[0].split()] if m else []
            mclk = int(m[1].split()[0], 16) if len(m) > 1 else None
            log = Path(f"{prefix}.log.bin").read_bytes().split(b"\0")[0].decode("latin1") if Path(f"{prefix}.log.bin").exists() else ""
        rep = [f"board: {board}", f"build: {d.name}", "cm_result: " + " ".join(f"{w:08x}" for w in words)]
        if mclk is not None:
            rep.append(f"mclkcfg: {mclk:08x}")
        rep.append(log)
        Path(f"{prefix}.run{k}.txt").write_text("\n".join(rep) + "\n")
        r = score(board, words, mclk, log) if log else None
        if r is None:
            print(f"run {k}: no finished report in {prefix}.run{k}.txt"); continue
        print(line(board, d.name, r), flush=True)


if __name__ == "__main__":
    main()
