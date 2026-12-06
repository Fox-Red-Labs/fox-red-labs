#!/bin/bash
# Three board runs of the walkthrough, each starting with a fresh flash of the image. Run from the repository root.
#   ports/zork/host/three_runs.sh <zork.out> <log-prefix, e.g. ports/zork/logs/run>
set -u
PROBE_SERIAL="${PROBE_SERIAL:?set PROBE_SERIAL to the XDS110 serial of your LaunchPad}"
R="$(cd "$(dirname "$0")/../../.." && pwd)"; IMG="$1"; P="$2"
for n in 1 2 3; do
  python3 "$R/tools/frl/lock.py" exec --serial "$PROBE_SERIAL" -- python3 "$R/ports/zork/host/zork_host.py" run "$IMG" "$R/ports/zork/scripts/walkthrough.txt" "$R/ports/zork/logs/mac.txt" "$P$n" > "$P$n-console.txt" 2>&1
  tail -1 "$P$n-console.txt"
done
