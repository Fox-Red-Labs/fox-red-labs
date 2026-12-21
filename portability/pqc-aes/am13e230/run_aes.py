#!/usr/bin/env python3
"""LP-AM13E230 hardware AES against tiny-AES-c: decode the lab's stored read-out, or run an image on a board you own.

BUILDS, NOT RUN: written 2026-12-20, never run on a board. The decoding was checked on the stored read-out only.

  python3 run_aes.py --check                       no hardware: decode am13e230/data/logs/crypto-O2-run1.txt (notebook only) and compare with the rows
  FRL_PROBE=<serial> python3 run_aes.py <build folder> [log prefix] [runs=3] [wait seconds=10]

<build folder> is build_aes.sh am13e230's out/am13e230/aes-O2 (crypto.out, crypto.map). The image times AES-256 ECB at 200 MHz (hardware AES
through DriverLib against tiny-AES-c) and the CRC unit; the structs ar2 and cr read 0xAE5B0001 and 0xC4C00001 in their first word when done.
The row 11.77 (aes_hw_cpb, 1 kB, key set inside the timing) is hw1k_keyin / 1024.

WHAT IT DOES TO THE BOARD: the first run WRITES FLASH (preflight_image.py, then `frl flash` erases and writes the main-flash sectors the image
covers; the board's own program there is gone, nothing restores it). Back up first and restore afterwards with frl. Never stop it while it
writes (a stopped write has left this board in a boot loop: am13e230/AGENTS.md, trap 10). Later runs only reset and read. Each run is one
OpenOCD session: zero both magic words, reset, wait, halt, dump ar2 (44 bytes) and cr (28 bytes). Needs FRL_PROBE and TI's OpenOCD; read
../../am13-run/am13run.py first. It prints the cycles, the cycles per byte and the speed-up the rows use; the bytes go to <log prefix>.run<k>.txt.
  FRL_PROBE=<serial> python3 run_aes.py out/am13e230/aes-O2 out/run/am13e230-aes
"""
import csv, re, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
AR2_MAGIC, CR_MAGIC = 0xAE5B0001, 0xC4C00001
AR2_NAMES = ["magic", "cpu_hz", "bad", "hw16_keyin", "hw16_keyout", "sw16_keyin", "sw16_keyout", "hw1k_keyin", "hw1k_keyout", "sw1k_keyin", "sw1k_keyout"]
CR_NAMES = ["magic", "cpu_hz", "bad", "hw_cycles", "sw_cycles", "hw_crc", "sw_crc"]


def words(raw, names):
    return dict(zip(names, (int.from_bytes(raw[i:i + 4], "little") for i in range(0, 4 * len(names), 4))))


def rows_from(ar2, cr):
    """The values the results rows store, from the decoded structs: {(test, variant): value}."""
    out = {}
    for size, n in (("16b", 16), ("1kb", 1024)):
        k = "16" if n == 16 else "1k"
        for kind in ("keyin", "keyout"):
            hw, sw = ar2[f"hw{k}_{kind}"], ar2[f"sw{k}_{kind}"]
            v = f"{size}-ecb-ticlang-o2-{kind}"
            out[("aes_hw_cpb", v)] = round(hw / n, 2)
            out[("aes_sw_cpb", v)] = round(sw / n, 2)
            out[("aes_speedup", v)] = round(sw / hw, 1)
    out[("aes_sw_1kb", "ticlang-o2-flash")] = ar2["sw1k_keyin"]
    out[("crc_speedup", "")] = round(cr["sw_cycles"] / cr["hw_cycles"], 2)
    return out


def lab_log(path):
    """The lab's read-out (am13e230/data/logs/crypto-O2-run1.txt): (ar2 words, cr words) from the 'ar2 @addr: hex' and 'cr @addr: hex' lines."""
    t = Path(path).read_text()
    a = re.search(r"^ar2 @0x[0-9a-f]+: ([0-9a-f]+)\s*$", t, re.M)
    c = re.search(r"^cr @0x[0-9a-f]+: ([0-9a-f]+)\s*$", t, re.M)
    if not (a and c):
        sys.exit(f"no ar2 and cr lines in {path}")
    return words(bytes.fromhex(a.group(1)), AR2_NAMES), words(bytes.fromhex(c.group(1)), CR_NAMES)


def check():
    log = REPO / "am13e230" / "data" / "logs" / "crypto-O2-run1.txt"
    if not log.exists():
        print("no am13e230/data/logs/crypto-O2-run1.txt in this copy: nothing to decode"); return 1
    ar2, cr = lab_log(log)
    bad = 0
    if ar2["magic"] != AR2_MAGIC or cr["magic"] != CR_MAGIC or ar2["bad"] or cr["bad"] or ar2["cpu_hz"] != 200000000:
        print(f"read-out is not a finished, correct run: ar2 magic {ar2['magic']:08x} bad {ar2['bad']}, cr magic {cr['magic']:08x} bad {cr['bad']}, {ar2['cpu_hz']} Hz"); bad += 1
    got = rows_from(ar2, cr)
    f = REPO / "data" / "results" / "am13e230.csv"
    want = {}
    if f.exists():
        want = {(r["test"], r["variant"]): float(r["value"]) for r in csv.DictReader(open(f, encoding="utf-8"))
                if r["status"] == "measured" and r["source"] == "am13e230/bench/crypto/main.c" and r["value"]}
    else:
        print("no data/results in this copy: values are printed, not compared")
    for k in sorted(got):
        if k[0] not in ("aes_hw_cpb", "aes_sw_cpb", "aes_speedup", "aes_sw_1kb"):
            continue
        w = want.get(k)
        ok = w is None and not want or (w is not None and abs(got[k] - w) < 1e-9)
        bad += not ok
        print(f"am13e230 {k[0]:11s} {k[1]:28s} decoded {got[k]:>10} row {w if w is not None else '-':>10}  {'OK' if ok else 'DIFFERENT'}")
    print("OK: every stored AES row decodes from the stored read-out" if not bad else f"{bad} problem(s)")
    return 1 if bad else 0


def run(d, prefix, runs, wait_s):
    sys.path.insert(0, str(REPO / "portability" / "am13-run"))
    import am13run
    img, mp = d / "crypto.out", d / "crypto.map"
    if not img.exists():
        sys.exit(f"no {img}: run build_aes.sh am13e230 first")
    a_ar2, a_cr = am13run.sym(mp, "ar2"), am13run.sym(mp, "cr")
    if a_ar2 is None or a_cr is None:
        sys.exit(f"ar2 or cr not found in {mp}: not the AES image")
    serial = am13run.probe()
    Path(prefix).parent.mkdir(parents=True, exist_ok=True)
    failed = 0
    for k in range(1, runs + 1):
        ra, rc = am13run.run_and_read(img, mp, serial, wait_s, [a_ar2, a_cr], [(a_ar2, 44), (a_cr, 28)], noflash=(k > 1))
        Path(f"{prefix}.run{k}.txt").write_text(f"ar2 @0x{a_ar2:08x}: {ra.hex()}\ncr @0x{a_cr:08x}: {rc.hex()}\n")
        ar2, cr = words(ra, AR2_NAMES), words(rc, CR_NAMES)
        if ar2["magic"] != AR2_MAGIC or cr["magic"] != CR_MAGIC:
            print(f"run {k}: not finished after {wait_s:g} s (ar2 magic {ar2['magic']:08x}, cr magic {cr['magic']:08x}); try a longer wait"); failed += 1; continue
        print(f"R,aes,am13e230,{d.name},cpu_hz={ar2['cpu_hz']},bad={ar2['bad']},hw1k_keyin={ar2['hw1k_keyin']},hw1k_cpb={ar2['hw1k_keyin'] / 1024:.2f},"
              f"sw1k_keyin={ar2['sw1k_keyin']},speedup={ar2['sw1k_keyin'] / ar2['hw1k_keyin']:.1f},crc_bad={cr['bad']}", flush=True)
        failed += bool(ar2["bad"] or cr["bad"])
    return failed


def main():
    if sys.argv[1:] == ["--check"]:
        sys.exit(check())
    if len(sys.argv) < 2 or sys.argv[1].startswith("-"):
        sys.exit(__doc__)
    prefix = sys.argv[2] if len(sys.argv) > 2 else "out/run/am13e230-aes"
    runs = int(sys.argv[3]) if len(sys.argv) > 3 else 3
    wait = float(sys.argv[4]) if len(sys.argv) > 4 else 10.0
    sys.exit(1 if run(Path(sys.argv[1]), prefix, runs, wait) else 0)


if __name__ == "__main__":
    main()
