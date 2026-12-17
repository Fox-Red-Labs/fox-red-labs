#!/bin/bash
# flash.sh <image.out> <probe serial>: make the connection file for that probe, then write, verify and start the image with DSLite (main flash only, no mass erase).
# The connection file is board/ccxml.template with the probe serial filled in; it is written to a temporary file and removed afterwards.
# DSLite ends with "Failed: Target is not halted" after "Program verification successful"; the image is written and running.
# DSLITE=<path to DSLite> overrides the default UniFlash 9.6.0 location.
[ -f "${1:-}" ] && [ -n "${2:-}" ] || { echo "usage: flash.sh <image.out> <probe serial>   (both are needed; nothing was sent to a probe)" >&2; exit 2; }
HERE="$(cd "$(dirname "$0")" && pwd)"
DSLITE="${DSLITE:-/Applications/ti/uniflash_9.6.0/deskdb/content/TICloudAgent/osx/ccs_base/DebugServer/bin/DSLite}"
[ -x "$DSLITE" ] || { echo "DSLite not found at $DSLITE (set DSLITE)" >&2; exit 2; }
CCXML="$(mktemp -t am13e230).ccxml"; trap 'rm -f "$CCXML"' EXIT
sed -e "s/@SERIAL@/$2/g" -e "s/@DEV@/AM13E23019/g" "$HERE/board/ccxml.template" > "$CCXML"
"$DSLITE" flash -c "$CCXML" -e -f -v -r 1 -u -t 60 "$1" 2>&1 | grep -E "verification|Failed|rror|Success"
