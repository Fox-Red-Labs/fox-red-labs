"""Replay the October sampler on December words. No board or simulated load model."""
import csv
import hashlib
import json
from math import isclose
from pathlib import Path
from statistics import correlation, mean
import subprocess
from types import SimpleNamespace

import check

HERE = Path(__file__).resolve().parent
OCTOBER = "40f8b30b32a1df07f45d9434ef08ca4da4a233e5"
POWER_TOLERANCE_W = 0.501e-9
SAMPLER = "am62l-evm/tools/pwr.py"
DIGEST = "adb987ddd55772fb221ab11c754c41f72e8a061ffa53260386f5f15159046e7a"


def original():
    source = subprocess.check_output(["git", "show", OCTOBER + ":" + SAMPLER], cwd=HERE)
    if hashlib.sha256(source).hexdigest() != DIGEST:
        raise ValueError("unreviewed sampler")
    return compile(source, SAMPLER, "exec")


def replay(program, samples):
    """Feed one run/phase to the unmodified loop. Other addresses are padding."""
    n = 0
    address = register = None
    state = {}
    previous = {a: 0.0 for a in check.RAILS}
    powers = {a: [] for a in check.RAILS}

    def select(fd, request, a):
        nonlocal address
        if request != 0x703:
            raise ValueError("unexpected ioctl")
        address = a

    def pointer(fd, data):
        nonlocal register
        register, = data

    def read(fd, size):
        field = {0: "config", 4: "shunt_word", 5: "bus_word"}[register]
        if address not in samples:
            return bytes(size)
        return int(samples[address][n][field], 16).to_bytes(size, "big")

    def next_poll(seconds):
        nonlocal n
        # Capture increments before the original script rounds its output.
        for a, (name, _) in check.RAILS.items():
            total = state["acc"][name][2]
            power = total - previous[a]
            if not isclose(power, float(samples[a][n]["power_w"]), rel_tol=0, abs_tol=POWER_TOLERANCE_W):
                raise ValueError(f"{name} sample {n}: October arithmetic differs from saved power")
            powers[a].append(power * 1000)
            previous[a] = total
        n += 1

    # Only the four in-memory substitutes below are importable by the pinned file.
    modules = {
        "os": SimpleNamespace(open=lambda *args: 1, O_RDWR=2, read=read, write=pointer),
        "fcntl": SimpleNamespace(ioctl=select),
        "sys": SimpleNamespace(argv=[SAMPLER, "60"]),
        "time": SimpleNamespace(time=lambda: n, sleep=next_poll),
    }
    state["__builtins__"] = {"bytes": bytes, "int": int, "float": float,
                             "print": lambda *args: None,
                             "__import__": lambda name, *args: modules[name]}
    exec(program, state)
    return powers


def compare(path):
    raw = path.read_bytes()
    if hashlib.sha256(raw).hexdigest() != path.with_suffix(".sha256").read_text().split()[0]:
        raise ValueError("capture digest mismatch")
    summary = check.summarize(path)
    program = original()
    groups = {}
    total = 0
    for row in csv.DictReader(raw.decode().splitlines()):
        total += 1
        key = (int(row["run"]), row["phase"])
        groups.setdefault(key, {}).setdefault(int(row["addr7"], 0), []).append(row)
    report = []
    windows = {}
    for (run, phase), samples in groups.items():
        for a, powers in replay(program, samples).items():
            name = check.RAILS[a][0]
            starts = [int(r["start_ns"]) for r in samples[a]]
            intervals = [(b-a) / 1e6 for a, b in zip(starts, starts[1:])]
            if min(intervals) <= 0:
                raise ValueError("nonmonotonic sample times")
            expected = summary["rails"][name][phase]["run_means_mW"][run-1]
            if abs(mean(powers) - expected) > 1e-9:
                raise ValueError("run mean mismatch")
            windows[name, run, phase] = powers
            report.append(dict(rail=name, run=run, phase=phase, samples=len(powers),
                               sample_min_mW=min(powers), sample_max_mW=max(powers),
                               replayed_mean_mW=mean(powers), mean_start_interval_ms=mean(intervals),
                               lag_one_power_correlation=correlation(powers[:-1], powers[1:])))
    # replay appends only after the individual power comparison succeeds.
    matched = sum(group["samples"] for group in report)
    if matched != total:
        raise ValueError(f"incomplete power replay: {matched}/{total}")
    # check.summarize requires complete, ordered 60-sample phases. These
    # are overlapping sensitivity checks, never additional replications.
    subsets = {"full": slice(None), "first_30": slice(30), "last_30": slice(30, None),
               "even_n": slice(0, None, 2), "odd_n": slice(1, None, 2)}
    paired = []
    for rail, run in sorted({(name, run) for name, run, _ in windows}):
        sleep = windows[rail, run, "sleep"]
        spin = windows[rail, run, "spin"]
        paired.append(dict(rail=rail, run=run, spin_minus_sleep_mW={
            key: mean(spin[part]) - mean(sleep[part]) for key, part in subsets.items()}))
    return dict(csv_sha256=summary["csv_sha256"], matched=matched, total=total,
                groups=report, paired_sensitivity=paired)


def report():
    first = compare(HERE / "readings.csv")
    second = compare(HERE / "bound/readings.csv")
    if first["csv_sha256"] == second["csv_sha256"]:
        raise ValueError("duplicate capture")
    return dict(sampler_revision=OCTOBER, sampler_sha256=DIGEST,
                scope="December raw words only. No October raw capture or bus replay.",
                power_comparisons=dict(matched=first["matched"] + second["matched"],
                                       total=first["total"] + second["total"],
                                       absolute_tolerance_W=POWER_TOLERANCE_W),
                sleep_first=first, spin_first=second)


if __name__ == "__main__":
    print(json.dumps(report(), indent=2, allow_nan=False))
