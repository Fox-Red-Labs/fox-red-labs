"""Size an INA228 comparison from saved snapshots. No counter data or device access."""
import csv
from fractions import Fraction as F
import hashlib
import io
import json
from pathlib import Path

import check

HERE = Path(__file__).resolve().parent
CAPTURES = {
    "readings.csv": "435048cbe72d07a05ff831325d7363ab9ac18179038f512c771160c5f69d690d",
    "bound/readings.csv": "2abcd8ca13181bda4c895f5a407fa273021b548c657093bf56dba5400df7671b",
}


def scales(mohm, config, adc_config, shunt_cal):
    # Deliberately restricted to the observed operating point. SLYS021A eqs 2, 6, 7.
    if (config, adc_config, shunt_cal) != (0, 0xFB68, 0x1000) or mohm not in (20, 100):
        raise ValueError("outside reviewed rail settings")
    charge_c = F(shunt_cal * 1000, 13_107_200_000 * mohm)
    return charge_c, F(256, 5) * charge_c


def sizes(q, e, seconds):
    # Quantization sensitivity if fractional increments persist internally.
    # One count per endpoint difference, two per contrast of two windows.
    if seconds <= 0:
        raise ValueError("need a positive window")
    return dict(seconds=seconds, uA_per_charge_count=float(q * 10**6 / seconds),
                mW_per_energy_count=float(e * 1000 / seconds),
                two_window_mW_for_two_counts=float(2 * e * 1000 / seconds))


def rail_plan(addr, examples, captures):
    name, mohm = check.RAILS[addr]
    q, e = scales(mohm, 0, 0xFB68, 0x1000)
    amps, watts = map(F, examples)
    pairs = {}
    for source, records in captures.items():
        def mean_power(run, phase):
            rows = records[name, run, phase]
            if len(rows) != 60:
                raise ValueError("incomplete comparison")
            return sum(ma * volts for _, _, ma, volts in rows) / len(rows)
        pairs[source] = [mean_power(run, "spin") - mean_power(run, "sleep") for run in (1, 2, 3)]
    return dict(charge_uC_per_count=float(q * 10**6), energy_uJ_per_count=float(e * 10**6),
                assumed_constant_A=float(amps), assumed_constant_W=float(watts),
                days_from_zero_to_positive_charge_boundary=float(2**39 * q / amps / 86400),
                days_from_zero_to_energy_boundary=float(2**40 * e / watts / 86400),
                snapshot_pair_deltas_mW=pairs,
                window_sensitivity=[sizes(q, e, t) for t in (3, 30, 90)])


def plan(root=HERE):
    captures = {}
    for name, expected in CAPTURES.items():
        path = root / name
        raw = path.read_bytes()
        if hashlib.sha256(raw).hexdigest() != expected:
            raise ValueError("outside reviewed capture: " + name)
        for r in csv.DictReader(io.StringIO(raw.decode())):
            scales(*(int(r[k], 0) for k in ("shunt_mohm", "config", "adc_config", "shunt_cal")))
        captures[name] = check.decode(path)
    return dict(scope="Planning only. No counter words captured. Zero-start times are hypothetical.",
                captures=CAPTURES, nominal_cycle_us=3 * 1052,
                rails={"VDD_CORE": rail_plan(64, ("0.4", "0.3"), captures),
                       "DVDD3V3": rail_plan(76, ("0.000986", "0.00324"), captures)})


if __name__ == "__main__":
    print(json.dumps(plan(), indent=2))
