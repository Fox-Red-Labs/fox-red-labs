#!/bin/bash
# Three board runs, each starting with a fresh flash of the image. Run from the repository root.
#   ports/berry/host/three_runs.sh <berry.out> <berry-ref> <berry source dir with tests/> <log-prefix, e.g. ports/berry/logs/run>
set -u
PROBE_SERIAL="${PROBE_SERIAL:?set PROBE_SERIAL to the XDS110 serial of your LaunchPad}"
R="$(cd "$(dirname "$0")/../../.." && pwd)"; IMG="$1"; REF="$2"; SRC="$3"; P="$4"
for n in 1 2 3; do
  python3 "$R/tools/frl/lock.py" exec --serial "$PROBE_SERIAL" -- python3 "$R/ports/berry/host/berry_host.py" run "$IMG" "$REF" "$SRC" "$P$n" > "$P$n-stdout.txt" 2>&1
  tail -2 "$P$n-stdout.txt"
done
