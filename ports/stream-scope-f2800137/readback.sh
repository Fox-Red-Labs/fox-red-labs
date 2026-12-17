#!/bin/bash
# Read the main flash through the probe into a file (read-only), optionally reset the chip afterwards.   PROBE=<serial> bash readback.sh <out.bin> [reset]
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; PROBE="${PROBE:?set PROBE}"; CCS="$(ls -d /Applications/ti/ccs*/ccs 2>/dev/null | tail -1)"; [ -n "${FRL_CCS:-}" ] && CCS="$FRL_CCS"
export FRL_PROBE="$PROBE"
for i in 1 2 3 4 5 6; do
  "$CCS/scripting/run.sh" "$HERE/host/flash_readback.js" "$@" > "$1.log" 2>&1 && grep -q "^saved" "$1.log" && { grep -E "saved|reset" "$1.log"; exit 0; }
  sleep 5
done
echo "readback failed; see $1.log"; exit 2
