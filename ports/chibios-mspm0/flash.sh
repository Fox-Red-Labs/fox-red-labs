#!/bin/bash
# flash.sh <image.out> <probe serial>: write, verify and start the image with DSLite (main flash only, no mass erase, NONMAIN never written).
[ -f "${1:-}" ] && [ -n "${2:-}" ] || { echo "usage: flash.sh <image.out> <probe serial>" >&2; exit 2; }
HERE="$(cd "$(dirname "$0")" && pwd)"
DSLITE="${DSLITE:-/Applications/ti/uniflash_9.6.0/dslite.sh}"
CCXML="$(mktemp -t g5187).ccxml"; trap 'rm -f "$CCXML"' EXIT
SRC="$(ls "$HERE"/../../mspm0g5187/MSPM0G5187_*.ccxml | head -1)"   # the board's connection file; its probe serial is swapped for yours
OLD="$(basename "$SRC" .ccxml)"; OLD="${OLD#MSPM0G5187_}"
sed "s/$OLD/$2/g" "$SRC" > "$CCXML"
"$DSLITE" --mode flash -c "$CCXML" -e -f -v -u "$1" 2>&1 | grep -E "verification|Failed|rror|Success"
