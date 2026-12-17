#!/bin/bash
# Load the built RAM image through the probe and start it:   PROBE=<probe serial> bash load.sh [out/scope.out]
# Retries (the debug server sometimes answers "Module Closed" on the first connect).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; PROBE="${PROBE:?set PROBE to the serial of your XDS110 probe}"; IMG="${1:-$HERE/out/scope.out}"
CCS="$(ls -d /Applications/ti/ccs*/ccs 2>/dev/null | tail -1)"; [ -n "${FRL_CCS:-}" ] && CCS="$FRL_CCS"
export FRL_PROBE="$PROBE"; mkdir -p "$HERE/out"
for i in 1 2 3 4 5 6; do
  "$CCS/scripting/run.sh" "$HERE/host/load.js" "$IMG" > "$HERE/out/load.log" 2>&1 && grep -q "firmware running" "$HERE/out/load.log" && { cat "$HERE/out/load.log"; exit 0; }
  sleep 5
done
echo "load failed; see out/load.log"; tail -5 "$HERE/out/load.log"; exit 2
