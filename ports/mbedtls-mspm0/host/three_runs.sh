#!/bin/bash
# Three board runs, each starting with a fresh flash of the image.   ports/mbedtls-mspm0/host/three_runs.sh <mbedtls.out> <log-prefix, e.g. ports/mbedtls-mspm0/logs/run>
set -u
PROBE_SERIAL="${PROBE_SERIAL:?set PROBE_SERIAL to the XDS110 serial of your LaunchPad}"; export PROBE_SERIAL
R="$(cd "$(dirname "$0")/../../.." && pwd)"; I="$1"; P="$2"
for n in 1 2 3; do
  python3 "$R/tools/frl/lock.py" exec --serial "$PROBE_SERIAL" -- python3 "$R/ports/mbedtls-mspm0/host/mbedtls_host.py" run "$I" "$P$n" > "$P$n-stdout.txt" 2>&1
  grep -E "^FAIL|^RESULT" "$P$n-stdout.txt"
done
