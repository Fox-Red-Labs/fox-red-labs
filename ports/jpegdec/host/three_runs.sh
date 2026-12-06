#!/bin/bash
# Three board runs, each starting with a fresh flash of the image.   ports/jpegdec/host/three_runs.sh <jpegdec.out> <jd_host_board> <log-prefix, e.g. ports/jpegdec/logs/run>
set -u
PROBE_SERIAL="${PROBE_SERIAL:?set PROBE_SERIAL to the XDS110 serial of your LaunchPad}"
R="$(cd "$(dirname "$0")/../../.." && pwd)"; I="$1"; M="$2"; P="$3"
for n in 1 2 3; do
  python3 "$R/tools/frl/lock.py" exec --serial "$PROBE_SERIAL" -- python3 "$R/ports/jpegdec/host/jpegdec_host.py" run "$I" "$M" "$P$n" > "$P$n-stdout.txt" 2>&1
  grep -E "^FAIL|^RESULT" "$P$n-stdout.txt"
done
