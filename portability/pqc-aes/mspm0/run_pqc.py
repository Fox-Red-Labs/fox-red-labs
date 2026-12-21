#!/usr/bin/env python3
"""Run the key-exchange image on an LP-MSPM0G3519 and read its report from RAM.

  FRL_PROBE=<your probe's serial> python3 run_pqc.py <image folder> <log prefix> [runs=3] [wait seconds=40]

<image folder> is what portability/boards/mspm0g3519/build_pqc.sh prints (it holds pqc.out). The probe serial is the one
`python3 tools/frl/frl.py detect` lists. Each run loads the image with DSLite, then one OpenOCD session resets the chip, waits,
halts it and reads two variables: pq (word 0 is 0x50510001 when the program has finished) and pqlog (the report text).
One session, because attaching OpenOCD resets this chip. The report goes to <log prefix>.run<k>.txt.
Does not restore the board: put your own program back with frl.
Run on an LP-MSPM0G3519 on 2026-12-20: three loads, known answers pass.
"""
import re, subprocess, sys, tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "frl"))
import labport  # noqa: E402
import toolfind  # noqa: E402

BOARD, DONE, LOG_BYTES = "mspm0g3519", 0x50510001, 12288   # LOG_BYTES: PQLOG_BYTES in pqc_board.c


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    img, prefix = Path(sys.argv[1]) / "pqc.out", sys.argv[2]
    runs = int(sys.argv[3]) if len(sys.argv) > 3 else 3
    wait_ms = int(float(sys.argv[4]) * 1000) if len(sys.argv) > 4 else 40000
    if not img.exists():
        sys.exit(f"no {img}: run portability/boards/mspm0g3519/build_pqc.sh first")
    probe = labport.probe(BOARD, required=True)
    ccxml = str(labport.ccxml(BOARD, f"tools/frl/ccxml/{BOARD}_xds110.ccxml"))
    dslite, ocd = toolfind.find("dslite")["exe"], toolfind.find("openocd")
    nm = Path(toolfind.find("ticlang")["path"]) / "bin" / "tiarmnm"
    names = subprocess.run([str(nm), str(img)], capture_output=True, text=True).stdout.split("\n")
    addr = {f[-1]: f[0] for f in (line.split() for line in names) if len(f) == 3}
    if "pq" not in addr or "pqlog" not in addr:
        sys.exit(f"{img} has no pq and pqlog variables: not the key-exchange image")
    scripts = ocd.get("scripts")
    base = [ocd["exe"]] + (["-s", scripts] if scripts else []) + ["-f", "interface/xds110.cfg", "-c", f"adapter serial {probe}",
            "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg"]
    Path(prefix).parent.mkdir(parents=True, exist_ok=True)
    failed = 0
    for k in range(1, runs + 1):
        if subprocess.run([dslite, "flash", "-c", ccxml, "-e", "-f", "-v", str(img)], capture_output=True).returncode:
            print(f"run {k}: flash failed"); failed += 1; continue
        with tempfile.TemporaryDirectory() as t:
            dump = Path(t) / "pqlog.bin"
            steps = ["gdb_port disabled", "tcl_port disabled", "telnet_port disabled", "init", "reset run", f"sleep {wait_ms}", "halt",
                     f"mdw 0x{addr['pq']} 6", f"dump_image {{{dump}}} 0x{addr['pqlog']} {LOG_BYTES}", "shutdown"]
            r = subprocess.run(base + [x for s in steps for x in ("-c", s)], capture_output=True, text=True)
            m = re.search(r"^0x[0-9a-f]+: ((?:[0-9a-f]{8} ?){6})", r.stdout + r.stderr, re.M)
            raw = dump.read_bytes() if dump.exists() else b""
        if not m or not raw:
            print(f"run {k}: OpenOCD read nothing: {(r.stderr or r.stdout).strip()[-200:]}"); failed += 1; continue
        pq = [int(w, 16) for w in m.group(1).split()]
        if pq[0] != DONE:
            print(f"run {k}: not finished after {wait_ms / 1000:g} s; give a longer wait as the fourth argument"); failed += 1; continue
        text = raw.split(b"\0", 1)[0].decode(errors="replace").replace("\r", "")
        Path(f"{prefix}.run{k}.txt").write_text(text)
        print(f"run {k}: done, ML-KEM known answers {'pass' if pq[4] else 'FAIL'}, ML-DSA known answers {'pass' if pq[5] else 'FAIL'}, "
              f"{text.count(chr(10))} lines in {prefix}.run{k}.txt", flush=True)
        failed += not (pq[4] and pq[5])
    return 1 if failed else 0


sys.exit(main())
