#!/bin/bash
# flash.sh <image.out>: write, verify and start one image with DSLite.
# Set FRL_CCXML=<your .ccxml for the board> or FRL_PROBE=<probe serial> (the script then fills tools/frl/ccxml/am13e230_xds110.ccxml).
# DSLite ends with "Failed: Target is not halted" after "Program verification successful"; that is harmless here.
# Back up the board's flash first (am13e230/AGENTS.md) and run `python3 tools/preflight_image.py am13e230 <image.out>` before flashing.
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
[ -n "${1:-}" ] || { echo "usage: flash.sh <image.out>"; exit 1; }
[ "${FRL_FLASH_WITH_RESET:-}" = 1 ] || { echo "flash.sh stops here: it passes -r 1 -u to DSLite, the flags in use when the board locked up on 2026-12-07 (FAQ.md). Use the write sequence in README.md, or set FRL_FLASH_WITH_RESET=1 to run it anyway."; exit 3; }
DSLITE="$(python3 "$REPO/tools/frl/toolpath.py" dslite)" || exit 2
CCXML="${FRL_CCXML:-}"
if [ -z "$CCXML" ]; then
  [ -n "${FRL_PROBE:-}" ] || { echo "Set FRL_CCXML=<your .ccxml> or FRL_PROBE=<probe serial> (no default probe)."; exit 2; }
  CCXML="$(mktemp -d)/am13e230.ccxml"; sed "s/{SERIAL}/$FRL_PROBE/" "$REPO/tools/frl/ccxml/am13e230_xds110.ccxml" > "$CCXML"
fi
"$DSLITE" flash -c "$CCXML" -e -f -v -r 1 -u -t 60 "$1" 2>&1 | grep -E "verification|Failed|rror|Success"
