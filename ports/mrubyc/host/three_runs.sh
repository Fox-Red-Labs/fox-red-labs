#!/bin/bash
# Three board runs, each starting with a fresh flash of the image. Run from the repository root.
#   ports/mrubyc/host/three_runs.sh <mrubyc.out> <mrubyc-ref> <mrb dir> <log prefix, e.g. ports/mrubyc/logs/run>
set -u
PROBE_SERIAL="${PROBE_SERIAL:?set PROBE_SERIAL to the XDS110 serial of your LaunchPad}"
R="$(cd "$(dirname "$0")/../../.." && pwd)"; IMG="$1"; REF="$2"; MD="$3"; P="$4"
for n in 1 2 3; do
  python3 "$R/tools/frl/lock.py" exec --serial "$PROBE_SERIAL" -- python3 "$R/ports/mrubyc/host/mrubyc_host.py" run "$IMG" "$REF" "$MD" "$P$n" > "$P$n-stdout.txt" 2>&1
  tail -1 "$P$n-stdout.txt"
done
