#!/usr/bin/env python3
"""Fail when an example .c differs from the git blob hash recorded in upstream.json (examples must stay byte-identical to upstream)."""
import json, subprocess, sys, pathlib
h = pathlib.Path(__file__).resolve().parent
bad = 0
for p, v in json.load(open(h / "upstream.json"))["files"].items():
    b = subprocess.check_output(["git", "hash-object", str(h / p)]).decode().strip()
    if b != v["blob"]: print("CHANGED", p, b, v["blob"]); bad = 1
print("examples unchanged:" , "FAIL" if bad else "OK")
sys.exit(bad)
