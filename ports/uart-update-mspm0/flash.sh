#!/bin/bash
# flash.sh <bl.out> <probe serial>: write, verify and start the bootloader with DSLite. Only the bootloader's 8 kB are erased (sector range 0 to 0x1FFF), so the confirm log and the
# slots stay; no mass erase, no NONMAIN. The connection file is made from board/ccxml.template with the probe serial filled in, in a temporary file.
# DSLITE=<path> overrides the default UniFlash 9.6.0 location.
[ -f "${1:-}" ] && [ -n "${2:-}" ] || { echo "usage: flash.sh <bl.out> <probe serial>   (both are needed; nothing was sent to a probe)" >&2; exit 2; }
HERE="$(cd "$(dirname "$0")" && pwd)"
DSLITE="${DSLITE:-/Applications/ti/uniflash_9.6.0/deskdb/content/TICloudAgent/osx/ccs_base/DebugServer/bin/DSLite}"
[ -x "$DSLITE" ] || { echo "DSLite not found at $DSLITE (set DSLITE)" >&2; exit 2; }
CCXML="$(mktemp -t mspm0g5187).ccxml"; trap 'rm -f "$CCXML"' EXIT
sed -e "s/@SERIAL@/$2/g" "$HERE/board/ccxml.template" > "$CCXML"
"$DSLITE" flash -c "$CCXML" -s FlashEraseSelection=6 -s FlashEraseSectorsStartAddress=0 -s FlashEraseSectorsEndAddress=0x1FFF -f -v -r 1 -u -t 60 "$1" 2>&1 | grep -E "verification|Failed|rror|Success|Warn"
