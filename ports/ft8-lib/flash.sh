#!/bin/bash
# flash.sh <image.out> <serial>: write, verify and start one image with DSLite (build in am13e230/AGENTS.md "Start a flashed image reliably").
# DSLite ends with "Failed: Target is not halted" after "Program verification successful"; that is harmless here.
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
DSLITE="${DSLITE:-$(python3 "$REPO/tools/frl/toolpath.py" dslite)}" || exit 2
"$DSLITE" flash -c "$REPO/am13e230/AM13E23019_$2.ccxml" -e -f -v -r 1 -u -t 60 "$1" 2>&1 | grep -E "verification|Failed|rror|Success" 
