"""Recompute every raw observation with rational arithmetic, independent of the C kit."""
import argparse
import csv
from fractions import Fraction as F
import hashlib
import json
from pathlib import Path
from statistics import mean, median, stdev

HERE = Path(__file__).resolve().parent
# TI SPRUJG8B table 2-30. No shunt was metered in this experiment.
RAILS = {64: ("VDD_CORE", 20), 76: ("DVDD3V3", 100)}


def signed(word):
    # Sign extend the left-aligned 24-bit register image before removing padding.
    return int.from_bytes(bytes.fromhex(word[2:]), 'big', signed=True) // 16


# Reviewed against the PROC181E1-1 design BOM, rows 147 and 146.
# These facts apply to design population only, never to an individual unit.
SHUNTS = {64: ("R184", F(1, 100)), 76: ("R197", F(5, 1000))}


def fitted_case(raw):
    doc = json.loads(raw)
    matches = [c for c in doc["fitted_cases"] if c["id"] == "tmds62levm-rails"]
    if len(matches) != 1:
        raise ValueError("need exactly one TMDS62LEVM fitted case")
    case, = matches
    rails = {}
    for r in case["rails"]:
        addr = int(r["address"], 0)
        if addr in rails:
            raise ValueError(f"duplicate rail address {addr:#x}")
        rails[addr] = r
    for addr, (name, mohm) in RAILS.items():
        r = rails.get(addr, {})
        ref, tol = SHUNTS[addr]
        source = r.get("population_source")
        if (r.get("population") != "fitted" or not isinstance(source, str)
                or not source.strip() or source.strip().lower() == "unknown"):
            raise ValueError(f"{name}: missing evidence of fitted shunt")
        if (r.get("refdes") != ref or r.get("name") != name
                or F(str(r.get("shunt_ohm"))) * 1000 != mohm or F(str(r.get("shunt_tol"))) != tol):
            raise ValueError(f"{name}: fitted-case mismatch with {ref}")
    return case


def decode(path, case_file=None, *, currents=None):
    case = fitted_case(case_file.read_bytes()) if case_file is not None else None
    return _decode(path, case, currents)


def _decode(path, case, currents):
    records = {}
    with path.open() as f:
        for idx, r in enumerate(csv.DictReader(f), start=2):
            addr = int(r["addr7"], 0)
            rail, resistance = RAILS[addr]
            cfg = int(r["config"], 0)
            adc = int(r["adc_config"], 0)
            narrow = (cfg >> 4) & 1
            if case is not None and (case["adcrange"] != narrow or int(case["adc_config"], 0) != adc):
                raise ValueError(f"line {idx}: fitted-case mismatch")
            if (int(r["shunt_mohm"]) != resistance or int(r["device"], 0) >> 4 != 0x228
                    or int(r["maker"], 0) != 0x5449 or adc & 0xb000 != 0xb000):
                raise ValueError(f"line {idx}: check device, mode and rail")
            # SLYS021A. No use of CURRENT, POWER or SHUNT_CAL.
            v = F(signed(r["bus_word"]), 5120)
            ma = F(signed(r["shunt_word"]) * 5, (64 if narrow else 16) * resistance)
            for name, val in (("bus_v", v), ("current_a", ma / 1000), ("power_w", v * ma / 1000)):
                if abs(F(r[name]) - val) > F(501, 10**12):
                    raise ValueError(f"line {idx}: {name} differs from register decode")
            if currents is not None:
                # Use the saved decimal independently of the register decode.
                currents.setdefault((rail, narrow), []).append(F(r["current_a"]) * 10**6)
            key = rail, int(r["run"]), r["phase"]
            group = records.setdefault(key, [])
            if int(r["n"]) != len(group):
                raise ValueError(f"line {idx}: missing sample")
            group.append((int(r["start_ns"]), int(r["end_ns"]), float(ma), float(v)))
    return records


def summarize(path, case_file=None):
    currents = {}
    raw = case_file.read_bytes() if case_file is not None else None
    case = fitted_case(raw) if raw is not None else None
    records = _decode(path, case, currents)
    expected = {(rail, run, phase) for rail, _ in RAILS.values()
                for run in (1, 2, 3) for phase in ("sleep", "spin")}
    if records.keys() != expected or any(len(g) != 60 for g in records.values()):
        raise ValueError("expected a complete paired comparison")
    result = {"csv_sha256": hashlib.sha256(path.read_bytes()).hexdigest(), "rails": {}}
    if case is not None:
        result["fitted_case_sha256"] = hashlib.sha256(raw).hexdigest()
        result["population_scope"] = "PROC181E1-1 BOM only. Physical revision and resistance unverified."
        result["checked_shunts"] = {RAILS[a][0]: ref for a, (ref, _) in SHUNTS.items()}
    for rail, mohm in RAILS.values():
        stats = {"current_spacing": []}
        for narrow in (0, 1):
            values = currents.get((rail, narrow))
            if not values:
                continue
            unique = sorted(set(values))
            # Missing codes can widen the observed spacing. A constant trace
            # gives no spacing evidence. Neither case proves a different shunt.
            gap = min((b - a for a, b in zip(unique, unique[1:])), default=None)
            stats["current_spacing"].append({
                "adcrange": narrow, "samples": len(values), "distinct": len(unique),
                "predicted_uA": (78.125 if narrow else 312.5) / mohm,
                "min_distinct_saved_uA": None if gap is None else float(gap),
            })
        trimmed = {}
        for phase in ("sleep", "spin"):
            groups = [records[rail, run, phase] for run in (1, 2, 3)]
            power = [[ma*v for _, _, ma, v in g] for g in groups]
            means = [mean(g) for g in power]
            # The first reading precedes the first wait in each phase.
            # Keep it in the primary result and show sensitivity separately.
            trimmed[phase] = [mean(g[1:]) for g in power]
            volts = [v for g in groups for _, _, _, v in g]
            currents_ma = [[ma for _, _, ma, _ in g] for g in groups]
            stats[phase] = {
                "run_means_mW": means, "median_mW": median(means),
                "sample_sd_run_means_mW": stdev(means),
                "mean_current_mA": mean(mean(g) for g in currents_ma),
                "current_pp_by_run_mA": [max(g)-min(g) for g in currents_ma],
                "bus_min_V": min(volts), "bus_max_V": max(volts),
            }
        # Replication unit = one matched run, not each register read.
        sleep, spin = (stats[k]["run_means_mW"] for k in ("sleep", "spin"))
        delta = [b-a for a, b in zip(sleep, spin)]
        stats["spin_minus_sleep_mW"] = delta
        stats["paired"] = {
            "pairs": len(delta), "mean_delta_mW": mean(delta),
            "sample_sd_delta_mW": stdev(delta),
            "min_spin_minus_max_sleep_mW": min(spin) - max(sleep),
            "delta_excluding_first_mW": [b-a for a, b in zip(trimmed["sleep"], trimmed["spin"])],
        }
        result["rails"][rail] = stats
    return result


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("csv", type=Path, nargs="?", default=HERE / "readings.csv")
    ap.add_argument("--fitted", type=Path, help="optional engineering.json for a post-run comparison")
    args = ap.parse_args()
    try:
        print(json.dumps(summarize(args.csv, args.fitted), indent=2))
    except (ValueError, TypeError, KeyError, OSError) as exc:
        ap.error(str(exc))
