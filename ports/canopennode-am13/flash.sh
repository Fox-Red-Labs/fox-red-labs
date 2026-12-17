#!/bin/bash
# flash.sh <image.out> <probe serial>: make the connection file for that probe, then write, verify and start the image with DSLite (am13e230/AGENTS.md "Start a flashed image reliably").
# The connection file is filled in from am13e230/tools/ccxml.template (the same file identify.sh makes), so nothing has to exist beforehand.
# DSLite ends with "Failed: Target is not halted" after "Program verification successful"; that is harmless here (main flash only, no mass erase).
# DSLITE=<path to DSLite> overrides the lookup of UniFlash's copy.
[ -f "${1:-}" ] && [ -n "${2:-}" ] || { echo "usage: flash.sh <image.out> <probe serial>   (both are needed; nothing was sent to a probe)" >&2; exit 2; }
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
DSLITE="${DSLITE:-$(python3 "$REPO/tools/frl/toolpath.py" dslite)}" || exit 2
CCXML="$(mktemp -t am13e230).ccxml"; trap 'rm -f "$CCXML"' EXIT
sed -e "s/@SERIAL@/$2/g" -e "s/@DEV@/AM13E23019/g" "$REPO/am13e230/tools/ccxml.template" > "$CCXML"
"$DSLITE" flash -c "$CCXML" -e -f -v -r 1 -u -t 60 "$1" 2>&1 | grep -E "verification|Failed|rror|Success"
