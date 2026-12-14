#!/usr/bin/env python3
"""A board's probe serial, serial port and filled .ccxml, with no serial written in the repository.

The serial comes from FRL_PROBE, else this bench's own entry in the git-ignored tools/benchmark/settings.local.json
("lab_probes": {"<board>": "<serial>"}, read by tools/frl/labprobe.py). The port comes from FRL_PORT, else the
probe's first macOS port, /dev/cu.usbmodem<serial>1. On any other machine with neither set, the answer is empty
and the script asks for one (python3 tools/frl/frl.py detect lists your probe's serial).

  python3 tools/frl/labport.py probe cc1354p10
  python3 tools/frl/labport.py port cc1354p10
  python3 tools/frl/labport.py ccxml cc1354p10 cc1354p10/CC1354P10.ccxml    prints the path of a filled copy in out/ccxml/

From Python: sys.path.insert(0, "<repo>/tools/frl"); import labport; labport.port("cc1354p10", required=True)
"""
import json
import os
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SETTINGS = REPO / "tools" / "benchmark" / "settings.local.json"


def probe(board, required=False):
    s = os.environ.get("FRL_PROBE", "").strip()
    if not s:
        try:
            s = (json.loads(SETTINGS.read_text(encoding="utf-8")).get("lab_probes") or {}).get(board, "").strip()
        except (OSError, ValueError):
            s = ""
    if required and not s:
        sys.exit(f"no probe serial for {board}: set FRL_PROBE=<probe serial> (python3 tools/frl/frl.py detect lists it)")
    return s


def port(board, required=False):
    p = os.environ.get("FRL_PORT", "").strip()
    if not p:
        s = probe(board)
        p = f"/dev/cu.usbmodem{s}1" if s else ""
    if required and not p:
        sys.exit(f"no serial port for {board}: set FRL_PORT=/dev/cu.usbmodem<probe serial>1 or FRL_PROBE=<probe serial>")
    return p


def ccxml(board, template, required=True, serial=None):
    """A copy of the .ccxml with the probe serial filled in, under out/ccxml/; the repository file keeps an empty serial.
    serial: a caller that already knows its probe (the board sweep's boards.json) passes it here."""
    s = serial or probe(board, required=required)
    src = Path(template)
    if not src.is_absolute():
        src = REPO / src
    text = re.sub(r'Value="[^"]*"(\s+id="SEPK\.POD_SERIAL")', lambda m: f'Value="{s}"{m.group(1)}', src.read_text(encoding="utf-8"))
    out = REPO / "out" / "ccxml" / f"{src.stem}-{board}.ccxml"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(text, encoding="utf-8")
    return out


def main(argv):
    if len(argv) < 2 or argv[0] not in ("probe", "port", "ccxml") or (argv[0] == "ccxml" and len(argv) < 3):
        print(__doc__.strip(), file=sys.stderr)
        return 2
    what, board = argv[0], argv[1]
    if what == "probe":
        print(probe(board))
    elif what == "port":
        print(port(board))
    else:
        print(ccxml(board, argv[2]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
