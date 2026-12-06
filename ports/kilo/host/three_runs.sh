#!/bin/bash
# Three board runs, each starting with a fresh flash of the image, at the proof's baud rate, then one quick run of the 115200 image for its timing.
#   ports/kilo/host/three_runs.sh <kilo.out at 921600> <kilo.out at 115200> <log-prefix, e.g. ports/kilo/logs/run>
set -u
PROBE_SERIAL="${PROBE_SERIAL:?set PROBE_SERIAL to the XDS110 serial of your LaunchPad}"
R="$(cd "$(dirname "$0")/../../.." && pwd)"; I9="$1"; I1="$2"; P="$3"
for n in 1 2 3; do
  python3 "$R/tools/frl/lock.py" exec --serial "$PROBE_SERIAL" -- python3 "$R/ports/kilo/host/kilo_host.py" run "$I9" 921600 "$P$n" > "$P$n-stdout.txt" 2>&1
  grep -E "^FAIL|^RESULT" "$P$n-stdout.txt"
done
python3 "$R/tools/frl/lock.py" exec --serial "$PROBE_SERIAL" -- python3 "$R/ports/kilo/host/kilo_host.py" run "$I1" 115200 "${P}-115200" --quick > "${P}-115200-stdout.txt" 2>&1
grep -E "^FAIL|^RESULT" "${P}-115200-stdout.txt"
python3 "$R/tools/frl/lock.py" exec --serial "$PROBE_SERIAL" -- "$R/mspm0l2228/bench/dsflash.sh" "$I9"
