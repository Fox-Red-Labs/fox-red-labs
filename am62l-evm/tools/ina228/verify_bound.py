"""Recompute the retained spin-first trial and its exact Explorer rows. No hardware."""
import argparse
import csv
import json
from pathlib import Path
import re
import subprocess

import bind
import check

ROOT = Path(__file__).resolve().parents[3]
HERE = Path(__file__).resolve().parent / "bound"
SOURCE = "am62l-evm/tools/ina228/bound/readings.csv"
REV = "2a5e4244701feccc195e9b8b111d28143c8b5961"
BINARY = "db9e84d7afb09b417b9cebffe2ef01f0c57cea789a84b6abbdc2db1b64060072"
CAPTURE = "2abcd8ca13181bda4c895f5a407fa273021b548c657093bf56dba5400df7671b"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def verify(folder=HERE, stack=None):
    path = folder / "readings.csv"
    require((folder / "revision").read_text().strip() == REV, "trial revision")
    hdr = (folder / "rails.h").read_bytes()
    if stack:
        require(bind.compile_stack(stack, source_rev=REV, repo=ROOT).encode() == hdr, "First Spin header")
    digest = bind.sha(hdr)
    require(digest == "6ec9814c4ea8a80886b39c4ba6bff069dd98d6caf523ec45e132875afa69de3b",
            "trial header")
    require((folder / "rails.sha256").read_text().split() == [digest, "rails.h"], "header receipt")
    for filename in ("session.txt", "initial-session.txt"):
        log = (folder / filename).read_text().splitlines()
        require(digest + "  am62l-evm/tools/ina228/rails.h" in log and BINARY + "  read" in log,
                "header or executable identity")
        require(any(line.startswith("binding=" + bind.REVIEWED + " board=") and
                    line.endswith(" dev=/dev/i2c-1 node=/sys/firmware/devicetree/base/bus@f0000/i2c@20010000")
                    for line in log), "adapter or binding identity")
    hashes = {}
    for line in (folder / "inputs.sha256").read_text().splitlines():
        sha, name = line.split()
        require(re.fullmatch(r"[a-z0-9._/-]+", name) and ".." not in name and name not in hashes,
                "bad source list")
        raw = subprocess.check_output(["git", "show", REV + ":" + name], cwd=ROOT)
        require(bind.sha(raw) == sha, "source mismatch " + name)
        hashes[name] = sha
    kit = "portability/parts/ina228/"
    files = ("ina228.c", "ina228.h", "ina228_contract.h")
    require(set(hashes) == {kit + n for n in files + ("contract.json",)} |
            {"portability/parts/port/part_port.h"} |
            {"am62l-evm/tools/ina228/" + n for n in ("read.c", "run.sh", "bind.py")}, "incomplete inputs")
    driver = bind.sha("".join(f"{n}:{hashes[kit+n]}\n" for n in files).encode())
    require(bind.sha(path.read_bytes()) == CAPTURE and
            (folder / "readings.sha256").read_text().split() == [CAPTURE, "readings.csv"], "trial CSV")
    summary = check.summarize(path)
    check.decode(folder / "initial.csv")
    for file, phases, runs, count in ((folder / "initial.csv", ("check",), 1, 1),
                                     (path, ("spin", "sleep"), 3, 60)):
        with file.open() as stream:
            rows = list(csv.DictReader(stream))
        expected = [(run, phase, n, addr) for run in range(1, runs+1) for phase in phases
                    for n in range(count) for addr in (64, 76)]
        require([(int(r["run"]), r["phase"], int(r["n"]), int(r["addr7"], 0)) for r in rows]
                == expected, "sample order or count")
        end = 0
        for r in rows:
            require(end < int(r["start_ns"]) < int(r["end_ns"]), "overlap or reversed clock")
            end = int(r["end_ns"])
            require([int(r[k], 0) for k in ("maker", "device", "config", "adc_config", "shunt_cal")]
                    == [0x5449, 0x2281, 0, 0xfb68, 0x1000], "ID or setting changed")
    return driver, summary


def results(driver, summary):
    for addr, (rail, mohm) in check.RAILS.items():
        for phase in ("spin", "sleep"):
            stats = summary["rails"][rail][phase]
            values = stats["run_means_mW"] + [stats["median_mW"]]
            conditions = (f"kit=ina228;kit_rev={driver};binding={bind.REVIEWED};quantity=rail_power_mW;"
                          f"reference=none;rail={rail};addr7={addr:#04x};nominal_mohm={mohm};"
                          f"phase={phase};order=spin-first;polls=60;adc_config=0xfb68;build={REV}")
            for i, value in enumerate(values):
                suffix = "median" if i == 3 else f"r{i+1}"
                variant = f"ina228-bound-{rail.lower().replace('_','-')}-{phase}-{suffix}"
                yield ["am62l-evm", "rail_observation_mw", variant, "measured", f"{value:.6f}", "",
                       "3" if i == 3 else "1", "", conditions, "2026-12-22", SOURCE, "pin-read",
                       "TMDS62LEVM Linux performance governor. Uncalibrated rail observation. "
                       "Median rows summarize the three run means. See verify_bound.py."]


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--stack", type=Path, help="also regenerate the header from the pinned First Spin stack")
    args = ap.parse_args()
    driver, report = verify(stack=args.stack)
    with (ROOT / "data/results/am62l-evm.csv").open() as stream:
        actual = [r for r in csv.reader(stream) if r[2].startswith("ina228-bound-")]
    require(actual == list(results(driver, report)), "recorded results differ from trial")
    print(json.dumps(dict(kit_rev=driver, binding=bind.REVIEWED, binary=BINARY, **report), indent=2))
