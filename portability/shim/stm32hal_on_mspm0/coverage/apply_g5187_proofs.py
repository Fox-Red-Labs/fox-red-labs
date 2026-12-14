#!/usr/bin/env python3
"""Moves the LP-MSPM0G5187 proofs from the PENDING-PROOFS-g5187*.json files into data/porting/impl/mspm0.json.

The data check accepts a proof on a board only when site/data/ports.json lists that board for the port. The port `stm32-hal-shim`
lists the LP-MSPM0G3507 and the LP-MSPM0G5187, so the proofs in the pending files can go in.
  apply_g5187_proofs.py [<pending file>...]     default: the newest dated PENDING-PROOFS-g5187-<date>.json in this folder (the undated first file was applied long ago; name it to run it again)
Each item is {id, proof, status} and may carry "new": {the whole row, for an id the data does not have yet} and "set": {field: value} for fields of the row that the run made stale (replace, trap, check).
status "append" keeps the row's status; any other value sets it and drops the built-on-the-other-board stand-in for the run.
Run from the repository root, then `python3 tools/port/tricks.py --check` and `python3 tools/port/render_pages.py`.   Idempotent."""
import json, pathlib, sys
HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[3]
ports = json.loads((ROOT / "site/data/ports.json").read_text())
port = next((p for p in ports["ports"] if p.get("id") == "stm32-hal-shim"), None)
if not port or "mspm0g5187" not in port.get("boards", []):
    sys.exit("site/data/ports.json does not list mspm0g5187 for stm32-hal-shim yet; nothing changed")
files = [pathlib.Path(a) for a in sys.argv[1:]] or sorted(HERE.glob("PENDING-PROOFS-g5187-*.json"))[-1:]
f = ROOT / "data/porting/impl/mspm0.json"
d = json.loads(f.read_text()); by = {e["id"]: e for e in d["impl"]}
n = 0
for pf in files:
    for item in json.loads(pf.read_text()):
        if item["id"] not in by and "new" in item:      # a row this run adds ("new": the whole row, without id and with an empty proof list)
            by[item["id"]] = dict(item["new"], id=item["id"]); d["impl"].append(by[item["id"]])
        e, p = by[item["id"]], item["proof"]
        e.update(item.get("set", {}))
        if any(q["board"] == "mspm0g5187" and q["path"] == p["path"] and q["what"] == p["what"] for q in e["proof"]): continue
        if item["status"] != "append":      # the built-on-the-other-board stand-in for this run is replaced by the run itself
            e["proof"] = [q for q in e["proof"] if not (q["level"] == "built" and q["path"] == p["path"] and "ran on the LP-MSPM0G5187" in q["what"])]
            e["status"] = item["status"]
        e["proof"].append(p); n += 1
f.write_text(json.dumps(d, indent=1) + "\n")
print("moved", n, "proofs from", len(files), "file(s)")
