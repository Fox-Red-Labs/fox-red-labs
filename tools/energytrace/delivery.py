#!/usr/bin/env python3
"""Which expected samples reached the gateway in time, and the energy per timely delivery. No radio or probe needed.

  python3 tools/energytrace/delivery.py EXPECTED.csv --acceptances GATEWAY.csv --complete --deadline-s 5 --energy-uj 900
  python3 tools/energytrace/delivery.py EXPECTED.csv --acceptances GATEWAY.csv --complete --deadline-s 5 \\
      --capture CAPTURE.csv --volts 3.3 --window 0 180000
  python3 tools/energytrace/delivery.py --recompute RESULT.json --deadline-s 10

Input: the expected samples (columns or keys sample_id, acquired_s) and the gateway's application acceptances (sample_id,
accepted_s), each a CSV or a JSON list. A radio packet seen by a sniffer or a link-layer acknowledgement is not an acceptance.
--complete states that the gateway log holds every acceptance for the window; this tool cannot check that. Leave out
--acceptances when there is no gateway log. An empty log is different: it says the gateway accepted nothing.

Time: latency = accepted_s - offset_s - acquired_s, where --offset-s is the gateway clock minus the source clock.
--uncertainty-s is how far the true latency may be from that figure, either way. A sample is timely when latency + uncertainty
is at most the deadline, late when latency - uncertainty is over it, and indeterminate between the two. A sample accepted more
than the uncertainty before it was acquired is refused: a clock or a sample id is wrong.

What it reports, and what it does not:
  status      per sample: timely, late, missing or indeterminate. The first acceptance decides; later ones are duplicates.
              "missing" needs a complete log and says nothing about the cause. With an incomplete log, a sample not seen, or
              seen only late, is indeterminate, because an earlier acceptance may not be in the log.
  timely      a low and a high count. They differ only when something is indeterminate.
  energy      the whole window's energy, failed attempts and repeats included, divided by the timely count. No timely sample:
              undefined, not zero. No gateway log: inconclusive.
  verdict     the requirement is that every expected sample is timely: pass, fail or inconclusive.
The result keeps the observations it was made from, so --recompute can apply another deadline without the input files.
Sample ids must be unique in the window. With --modulus M the gateway log carries the id modulo M; a window in which two
expected ids share that remainder is refused, not sorted out by time.
"""
import argparse
import csv
import json
import math
import sys

import charge

TOL_S = 1e-9


class DeliveryError(ValueError):
    pass


def _int(value, what):
    if isinstance(value, str):
        try:
            return int(value.strip())
        except ValueError:
            pass
    elif isinstance(value, int) and not isinstance(value, bool):
        return value
    raise DeliveryError(f"{what}: {value!r} is not a whole number")


def _num(value, what):
    try:
        x = float(value)
    except (TypeError, ValueError):
        raise DeliveryError(f"{what}: {value!r} is not a number") from None
    if isinstance(value, bool) or not math.isfinite(x):
        raise DeliveryError(f"{what}: {value!r} is not a number")
    return x


def load(path, time_key):
    """Read a CSV or JSON list of records holding sample_id and time_key. Returns [(sample_id, time_s)]."""
    with open(path, encoding="utf-8-sig", newline="") as f:
        if str(path).lower().endswith(".json"):
            try:
                records = json.load(f)
            except json.JSONDecodeError as e:
                raise DeliveryError(f"{path}: not JSON: {e}") from None
            if not isinstance(records, list) or not all(isinstance(r, dict) for r in records):
                raise DeliveryError(f"{path}: needs a list of objects")
        else:
            rd = csv.DictReader(f)
            cols = rd.fieldnames or []
            if "sample_id" not in cols or time_key not in cols:
                raise DeliveryError(f"{path}: needs columns sample_id and {time_key}, has {cols}")
            records = list(rd)
    out = []
    for r in records:
        if "sample_id" not in r or time_key not in r:
            raise DeliveryError(f"{path}: a record lacks sample_id or {time_key}")
        out.append((_int(r["sample_id"], "sample_id"), _num(r[time_key], time_key)))
    return out


def _match(expected, acceptances, modulus):
    """Sort acceptance times by expected sample. Returns ({sample_id: [accepted_s]}, [(unknown_id, accepted_s)])."""
    ids = [s for s, _ in expected]
    if len(set(ids)) != len(ids):
        raise DeliveryError("an expected sample id appears twice; ambiguous (for a wrapping counter, give a shorter window)")
    if modulus is not None:
        if modulus < 2:
            raise DeliveryError("the modulus must be 2 or more")
        if len({s % modulus for s in ids}) != len(ids):
            raise DeliveryError(f"two expected ids are equal modulo {modulus}; ambiguous, give a shorter window")
    key = (lambda s: s) if modulus is None else (lambda s: s % modulus)
    by_key = {key(s): s for s in ids}
    got, unknown = {s: [] for s in ids}, []
    for sid, t in acceptances:
        if modulus is not None and not 0 <= sid < modulus:
            raise DeliveryError(f"received id {sid} is outside 0 to {modulus - 1}")
        if sid in by_key:
            got[by_key[sid]].append(t)
        else:
            unknown.append((sid, t))
    return got, unknown


def classify(expected, acceptances, deadline_s, complete=False, uncertainty_s=0.0, offset_s=0.0, modulus=None,
             energy_uj=None):
    """Classify every expected sample. expected and acceptances are [(sample_id, time_s)]; acceptances None means no log."""
    expected = [(_int(s, "sample_id"), _num(t, "acquired_s")) for s, t in expected]
    if not expected:
        raise DeliveryError("no expected samples")
    have_log = acceptances is not None
    if complete and not have_log:
        raise DeliveryError("there is no gateway log to call complete")
    log = [(_int(s, "sample_id"), _num(t, "accepted_s")) for s, t in acceptances] if have_log else []
    deadline_s, uncertainty_s = _num(deadline_s, "deadline"), _num(uncertainty_s, "uncertainty")
    offset_s = _num(offset_s, "offset")
    if deadline_s <= 0 or uncertainty_s < 0:
        raise DeliveryError("the deadline must be over zero and the uncertainty zero or more")
    if energy_uj is not None:
        energy_uj = _num(energy_uj, "energy")
        if energy_uj <= 0:
            raise DeliveryError("the window energy must be over zero")
    got, unknown = _match(expected, log, modulus)

    samples = []
    for sid, acquired in expected:
        latencies = sorted(t - offset_s - acquired for t in got[sid])
        first = latencies[0] if latencies else None
        if first is not None and first + uncertainty_s < -TOL_S:
            raise DeliveryError(f"sample {sid} was accepted {-first:g} s before it was acquired; check the clocks and ids")
        if first is None:
            if not have_log:
                status, why = "indeterminate", "no gateway log"
            elif complete:
                status, why = "missing", "not in the complete log, cause unknown"
            else:
                status, why = "indeterminate", "not in the log, which is incomplete"
        elif first + uncertainty_s <= deadline_s + TOL_S:
            status, why = "timely", None
        elif first - uncertainty_s <= deadline_s + TOL_S:
            status, why = "indeterminate", "latency is within the clock uncertainty of the deadline"
        elif complete:
            status, why = "late", None
        else:
            status, why = "indeterminate", "seen late, but an earlier acceptance may be missing from the log"
        samples.append({"sample_id": sid, "acquired_s": acquired, "status": status, "reason": why,
                        "acceptances": len(latencies), "duplicates": max(0, len(latencies) - 1),
                        "first_latency_s": first})

    n = len(samples)
    low = sum(s["status"] == "timely" for s in samples)
    high = low + sum(s["status"] == "indeterminate" for s in samples)
    if not have_log:
        verdict = "inconclusive"
    elif any(s["status"] in ("late", "missing") for s in samples):
        verdict = "fail"
    else:
        verdict = "pass" if low == n else "inconclusive"

    energy = {"window_uJ": energy_uj, "low_uJ": None, "high_uJ": None}
    if not have_log:
        energy["status"] = "inconclusive"
    elif energy_uj is None:
        energy["status"] = "no energy given"
    elif high == 0:
        energy["status"] = "undefined: no timely delivery"
    else:
        # fewer timely samples means more energy each; with a low count of zero there is no upper bound
        energy["low_uJ"] = energy_uj / high
        energy["high_uJ"] = energy_uj / low if low else None
        energy["status"] = "value" if low == high else "interval"

    return {"verdict": verdict,
            "expected": n,
            "acceptances": len(log) if have_log else None,
            "distinct_received": sum(s["acceptances"] > 0 for s in samples) if have_log else None,
            "unexpected_ids": sorted({s for s, _ in unknown}),
            "timely": {"low": low, "high": high},
            "timely_ratio": {"low": low / n, "high": high / n},
            "energy_per_timely": energy,
            "samples": samples,
            "observations": {"expected": [list(p) for p in expected],
                             "acceptances": [list(p) for p in log] if have_log else None,
                             "complete": bool(complete), "deadline_s": deadline_s, "uncertainty_s": uncertainty_s,
                             "offset_s": offset_s, "modulus": modulus, "energy_uj": energy_uj}}


def recompute(result, **changes):
    """Classify again from a result's stored observations, with any of them changed, for example deadline_s=10."""
    try:
        obs = dict(result["observations"])
    except (KeyError, TypeError):
        raise DeliveryError("not a result of this tool: no observations") from None
    obs.update(changes)
    try:
        return classify(**obs)
    except TypeError:
        raise DeliveryError("the stored observations are incomplete or have unknown fields") from None


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("expected", nargs="?")
    ap.add_argument("--acceptances")
    ap.add_argument("--complete", action="store_true")
    ap.add_argument("--recompute", metavar="RESULT_JSON")
    ap.add_argument("--deadline-s", type=float)
    ap.add_argument("--uncertainty-s", type=float)
    ap.add_argument("--offset-s", type=float)
    ap.add_argument("--modulus", type=int)
    ap.add_argument("--energy-uj", type=float)
    ap.add_argument("--capture", help="a current capture as charge.py reads it; its energy is the window energy")
    ap.add_argument("--volts", type=float)
    ap.add_argument("--window", nargs=2, type=float, metavar=("START_MS", "END_MS"))
    a = ap.parse_args(argv)
    if a.capture and a.energy_uj is not None:
        ap.error("give --capture or --energy-uj, not both")
    if (a.volts is not None or a.window) and not a.capture:
        ap.error("--volts and --window go with --capture")
    given = {k: v for k, v in (("deadline_s", a.deadline_s), ("uncertainty_s", a.uncertainty_s), ("offset_s", a.offset_s),
                               ("modulus", a.modulus), ("energy_uj", a.energy_uj)) if v is not None}
    try:
        if a.capture:
            bin_ms, rows = charge.load(a.capture, a.volts)
            given["energy_uj"] = charge.integrate(bin_ms, rows, tuple(a.window) if a.window else None)["energy_uJ"]
        if a.recompute:
            if a.expected or a.acceptances or a.complete:
                ap.error("--recompute uses the stored observations; give no input files or --complete")
            with open(a.recompute, encoding="utf-8") as f:
                out = recompute(json.load(f), **given)
        else:
            if not a.expected or a.deadline_s is None:
                ap.error("give the expected samples and --deadline-s, or --recompute")
            log = load(a.acceptances, "accepted_s") if a.acceptances else None
            out = classify(load(a.expected, "acquired_s"), log, complete=a.complete, **given)
    except (DeliveryError, charge.CaptureError, json.JSONDecodeError) as e:
        print(f"refused: {e}", file=sys.stderr)
        return 2
    print(json.dumps(out, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
