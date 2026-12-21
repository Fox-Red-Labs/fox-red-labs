#!/bin/bash
# Flash one pqc image to the LP-EM-CC2340R5 and capture its report, N times (separate loads).
#   run under the probe lock:  python3 tools/frl/lock.py exec --serial <probe serial> -- ./run.sh <image dir> <run-log prefix> [runs=3]
# <image dir> is a build.sh output folder (image.hex, build-id.txt, ccfg.txt). Does not restore the board; do that afterwards with the backup.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../../.." && pwd)"
D="${1:?image dir}"; P="${2:?log prefix}"; N="${3:-3}"
DSLITE="$(python3 "$REPO/tools/frl/toolpath.py" dslite)" || exit 2
CCXML="$(python3 "$REPO/tools/frl/labport.py" ccxml cc2340r5 cc2340r5/CC2340R5.ccxml)" || exit 2
DEV="${SERIAL_DEV:-${FRL_PORT:-$(python3 "$REPO/tools/frl/labport.py" port cc2340r5)}}"
[ -n "$DEV" ] || { echo "no serial port: set FRL_PORT=/dev/cu.usbmodem<probe serial>1 or FRL_PROBE=<probe serial>"; exit 2; }
grep -q CCFG_PERMISSION_ALLOW "$D/ccfg.txt" || { echo "no CCFG check"; exit 4; }
for k in $(seq 1 "$N"); do
  python3 "$REPO/portability/pqc-aes/common/capture.py" "$DEV" "$(cat "$D/build-id.txt")" "$P.run$k.txt" 240 &
  L=$!; sleep 1
  "$DSLITE" flash -c "$CCXML" -e -f -u "$D/image.hex" > "$P.run$k.flash.txt" 2>&1
  tail -1 "$P.run$k.flash.txt"
  wait $L; echo "run $k capture exit $?"
done
