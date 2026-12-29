"""Offline VDD_CORE cross-check. Compile only a trusted First Spin example header."""
import argparse
import csv
from decimal import Decimal
import json
from pathlib import Path
import subprocess
import sys
import tempfile

import bind
import check as rail_check
import verify_bound

CASE = "chain/examples/compose/tmds62levm-vdd-core"
BINDING = "chain/stacks/tmds62levm-ina228/out/binding.json"
PARTS = verify_bound.ROOT / "portability/parts"
HOST = PARTS / "experiments/opt3001_g5187/host"
# ADCRANGE=0 in the reviewed capture. The software rejects both endpoint codes.
STEP_V = (Decimal("0.0000003125"), Decimal("0.000000078125"))
LAST_POSITIVE_CODE = (1 << 19) - 2


def number(doc, key):
    value = doc.get(key)
    if type(value) not in (int, Decimal) or not Decimal(value).is_finite() or value < 0:
        raise ValueError("missing or invalid " + key)
    return Decimal(value)


def assess(req, raw_binding):
    # Match the measured instance before accepting any supplied fitted values.
    doc = json.loads(raw_binding, object_pairs_hook=bind.unique)
    digest = doc.pop("binding_sha256")
    if digest != bind.REVIEWED or bind.sha(json.dumps(doc, sort_keys=True, separators=(",", ":")).encode()) != digest:
        raise ValueError("outside reviewed binding")
    bus, = doc["buses"]
    target, = [t for t in bus["targets"] if t["measurement"]["rail"] == "VDD_CORE"]
    rail = target["measurement"]
    shunt = Decimal(str(rail["shunt_ohm"]))
    tolerance = Decimal(str(rail["shunt_tolerance_pct"])) / 100
    if (int(req["fitted_address"], 0) != target["addr7"]
            or number(req, "bus_voltage_v") != Decimal(str(rail["rail_nominal_v"]))
            or number(req, "fixed_shunt_ohm") != shunt
            or number(req, "fixed_shunt_tolerance") != tolerance):
        raise ValueError("requirement conflicts with the VDD_CORE binding")
    amps = number(req, "max_current_a")
    limit = number(req, "max_burden_v")
    resolution = number(req, "resolution_a")
    if not amps or not limit or not resolution:
        raise ValueError("positive current, resolution and burden limit required")
    return dict(binding=digest, rail=rail["rail"],
                **limits(amps, shunt, tolerance, limit, resolution, 0))


def limits(amps, shunt, tolerance, limit, resolution, adcrange):
    if type(adcrange) is not int or adcrange not in (0, 1):
        raise ValueError("invalid ADCRANGE")
    if not 0 <= tolerance < 1 or min(amps, shunt, limit, resolution) <= 0:
        raise ValueError("invalid shunt or request")
    step = STEP_V[adcrange]
    nominal = amps * shunt
    upper = nominal * (1 + tolerance)
    # Compare to the last accepted positive code center. No assumption
    # about rounding between codes or a guarantee against analog error.
    last = step * LAST_POSITIVE_CODE
    low_r = shunt * (1 - tolerance)
    return dict(adcrange=adcrange, shunt_ohm=float(shunt),
                tolerance_fraction=float(tolerance), max_current_a=float(amps),
                nominal_mV=float(1000 * nominal), upper_mV=float(1000 * upper),
                limit_mV=float(1000 * limit), burden_within_limit=upper <= limit,
                below_positive_range=upper < step * (1 << 19),
                last_accepted_positive_code=LAST_POSITIVE_CODE,
                last_accepted_positive_mV=float(1000 * last),
                within_observer_codes=upper <= last,
                worst_register_step_A=float(step / low_r),
                register_step_within_request=step <= resolution * low_r)


def design_ranges(fs):
    """Fresh designs only. No board, binding, or captured load implied."""
    cases = []
    for amps, burden in [("4.09", "0.042"), ("5", "0.060")]:
        command = ["chain/tools/block_design.py", "library/blocks/isense-ina228-single",
                   "--imax", amps, "--burden", burden, "--shunt-tol", "0.01",
                   "--vbus", "12", "--resolution", "0.001"]
        raw = subprocess.check_output([sys.executable, "-B", *command], cwd=fs)
        design = json.loads(raw, parse_float=Decimal, object_pairs_hook=bind.unique)
        row = limits(Decimal(amps), number(design, "shunt_ohm"), Decimal("0.01"),
                     Decimal(burden), Decimal("0.001"), design["adcrange"])
        cases.append(dict(row, command=command, verdict=design["verdict"], output_sha256=bind.sha(raw)))
    return dict(cases=cases, scope="Selected range, burden and register steps only. No board or capture.")


def coverage(rows, amps, shunt, tolerance, limit):
    """Sensitivity to R only. Do not infer a continuous peak from sparse observations."""
    low_r, high_r = shunt * (1 - tolerance), shunt * (1 + tolerance)
    counts = [0, 0, 0]
    peak = None
    total = 0
    for r in rows:
        if int(r["addr7"], 0) != 0x40:
            continue
        if int(r["config"], 0) & 0x10:
            raise ValueError("unexpected narrow range in bound capture")
        total += 1
        drop = abs(rail_check.signed(r["shunt_word"])) * Decimal("0.0000003125")
        for i, resistance in enumerate((high_r, shunt, low_r)):
            counts[i] += drop > amps * resistance
        if peak is None or drop > peak:
            peak = drop
    if total != 360:
        raise ValueError("incomplete bound core capture")
    return dict(samples=total, over_at_high_R=counts[0], over_at_nominal_R=counts[1], over_at_low_R=counts[2],
                max_observed_abs_drop_mV=float(peak * 1000),
                max_observed_nominal_A=float(peak / shunt),
                covers_saved_nominal=counts[1] == 0,
                covers_saved_across_tolerance=counts[2] == 0,
                min_allowance_covering_samples_A_at_low_R=float(peak / low_r),
                burden_ceiling_A_at_high_R=float(limit / high_r))


def check(fs, case):
    req = (case / "requirement.json").read_bytes()
    request = json.loads(req, parse_float=Decimal, object_pairs_hook=bind.unique)
    result = assess(request, (fs / BINDING).read_bytes())
    verify_bound.verify()
    with (verify_bound.HERE / "readings.csv").open() as stream:
        result["observed_coverage"] = coverage(csv.DictReader(stream), number(request, "max_current_a"),
                                               number(request, "fixed_shunt_ohm"),
                                               number(request, "fixed_shunt_tolerance"),
                                               number(request, "max_burden_v"))
    config = (case / "out/7-config.h").read_bytes()
    # Freeze exactly the bytes whose digest we report, including their macros.
    with tempfile.TemporaryDirectory() as tmp:
        header, exe = Path(tmp) / "compose.h", Path(tmp) / "replay"
        header.write_bytes(config)
        subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-DINA228_REPLAY",
                        "-DREPLAY_COMPOSE", "-DEXPECTED_AMPS=" + repr(result["max_current_a"]),
                        "-include", header, "-I", HOST, "-I", PARTS / "port", "-I", PARTS / "ina228",
                        HOST / "replay_ina228.c", PARTS / "port/part_port_mspm0g5187.c",
                        PARTS / "ina228/ina228.c", "-lm", "-o", exe], check=True)
        with (verify_bound.HERE / "readings.csv").open("rb") as trace:
            subprocess.run([exe, "0x40"], stdin=trace, stdout=subprocess.PIPE, cwd=tmp, check=True)
    return dict(result, requirement_sha256=bind.sha(req), header_sha256=bind.sha(config),
                capture_sha256=verify_bound.CAPTURE, replayed_core_samples=360,
                scope="Host replay, shunt tolerance and register steps only. No effective resolution, "
                      "board execution, calibration or thermal margin.")


def passes_limits(row):
    return (row["burden_within_limit"] and row["below_positive_range"]
            and row["within_observer_codes"] and row["register_step_within_request"])


def passes(report):
    return passes_limits(report) and report["observed_coverage"]["covers_saved_across_tolerance"]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("first_spin", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--design-ranges", action="store_true", help="test two designs without a fitted board")
    mode.add_argument("--case", type=Path, help="trusted folder with requirement.json and out/7-config.h")
    args = parser.parse_args()
    try:
        if args.design_ranges:
            report = design_ranges(args.first_spin)
        else:
            report = check(args.first_spin, args.case or args.first_spin / CASE)
    except (KeyError, ValueError, TypeError, OSError, subprocess.CalledProcessError) as error:
        parser.error(str(error))
    print(json.dumps(report, indent=2))
    ok = all(map(passes_limits, report["cases"])) if args.design_ranges else passes(report)
    raise SystemExit(0 if ok else 1)
