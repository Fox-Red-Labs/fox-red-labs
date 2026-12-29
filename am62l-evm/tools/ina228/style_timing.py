"""Offline timing audit only. No assumption about ADC phase or load stationarity."""
import csv
import hashlib
import json
from pathlib import Path
from statistics import median
import sys

ORDER = ("combined", "split", "split", "combined", "split", "combined", "combined", "split")
READS = [(a, r) for a in (0x40, 0x4c) for r in (0x3e, 0x3f, 0, 1, 2, 4, 5)]
PERIOD = 50_000_000


def audit(rows):
    if len(rows) != 120 * len(READS):
        raise ValueError("need all 120 slots and both seven-register sequences")
    epoch = int(rows[0]["target_ns"])
    prior = 0
    offsets = {}
    for i, row in enumerate(rows):
        slot, index = divmod(i, len(READS))
        address, reg = READS[index]
        style = ORDER[slot % len(ORDER)]
        target = epoch + slot * PERIOD
        if (int(row["slot"]), int(row["target_ns"]), row["style"], int(row["addr7"], 0),
                int(row["reg"], 0)) != (slot, target, style, address, reg):
            raise ValueError(f"row {i+2}: schedule or register mismatch")
        if row["status"] != "0" or not 0 <= int(row["word"], 0) < 1 << (24 if reg in (4, 5) else 16):
            raise ValueError(f"row {i+2}: incomplete transfer")
        start, end = int(row["start_ns"]), int(row["end_ns"])
        if not max(prior, target) <= start <= end < target + PERIOD:
            raise ValueError(f"row {i+2}: overlapping, reversed or late transfer")
        prior = end
        rx = row["split_read_ns"]
        if ((style == "split" and (not rx or not start <= int(rx) <= end))
                or (style == "combined" and rx)):
            raise ValueError(f"row {i+2}: invalid receive timestamp")
        if reg in (4, 5):
            offsets.setdefault((address, reg, style), []).append(start - target)
    result = []
    for (address, reg, style), values in offsets.items():
        result.append(dict(addr7=hex(address), register="VSHUNT" if reg == 4 else "VBUS", style=style,
                           samples=len(values), min_ns=min(values), median_ns=median(values), max_ns=max(values)))
    return dict(transfers=len(rows), request_start_offset_from_slot=result,
                scope="Monotonic host request timing only. Neither wire timing nor ADC conversion time.")


def report(path):
    data = path.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    if path.with_suffix(".sha256").read_text().split() != [digest, path.name]:
        raise ValueError("missing or mismatched completed capture digest")
    return dict(csv_sha256=digest, **audit(list(csv.DictReader(data.decode().splitlines()))))


if __name__ == "__main__":
    print(json.dumps(report(Path(sys.argv[1])), indent=2))
