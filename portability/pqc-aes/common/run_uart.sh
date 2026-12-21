#!/bin/bash
# Flash one image to a CC23xx or CC27xx LaunchPad and capture its report from the backchannel UART, N times (a separate load each time).
#   FRL_PROBE=<your probe's serial> ./run_uart.sh <board> <image dir> <log prefix> [runs=3] [timeout seconds=300]
# <board> is cc2755p10 or cc2340r5. <image dir> is a build script's output folder (image.hex, build-id.txt, ccfg.txt).
# Writes <log prefix>.run<k>.txt (the report), .run<k>.stamps.txt (every line with its host time) and .run<k>.flash.txt.
# The probe serial is the one python3 tools/frl/frl.py detect lists; set FRL_PORT to the serial port if yours is not
# /dev/cu.usbmodem<serial>1. Run it under the probe lock if another program may use the probe:
#   python3 tools/frl/lock.py exec --serial <probe serial> -- ./run_uart.sh ...
# Does not restore the board afterwards: put your own firmware back with frl (frl backup before, frl restore after).
# Builds, not run from this copy: it has not been run since the probe and tool lookup were added.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; TP="$REPO/tools/frl/toolpath.py"
BOARD="${1:?board: cc2755p10 or cc2340r5}"; D="${2:?image dir}"; P="${3:?log prefix}"; N="${4:-3}"; LIMIT="${5:-300}"
case "$BOARD" in cc2755p10|cc2340r5) ;; *) echo "board must be cc2755p10 or cc2340r5"; exit 2;; esac
[ -n "${FRL_PROBE:-}" ] || { echo "set FRL_PROBE=<probe serial> (python3 tools/frl/frl.py detect lists it)"; exit 2; }
DSLITE="$(python3 "$TP" dslite)" || exit 2
CCXML="$(python3 "$REPO/tools/frl/labport.py" ccxml "$BOARD" "tools/frl/ccxml/${BOARD}_xds110.ccxml")" || exit 2
DEV="${FRL_PORT:-$(python3 "$REPO/tools/frl/labport.py" port "$BOARD")}"
[ -n "$DEV" ] && [ -e "$DEV" ] || { echo "no serial port at '$DEV': set FRL_PORT"; exit 2; }
grep -q CCFG_PERMISSION_ALLOW "$D/ccfg.txt" || { echo "no CCFG check in $D"; exit 4; }
mkdir -p "$(dirname "$P")"
for k in $(seq 1 "$N"); do
  python3 "$HERE/capture.py" "$DEV" "$(cat "$D/build-id.txt")" "$P.run$k.txt" "$LIMIT" &
  L=$!; sleep 1
  "$DSLITE" flash -c "$CCXML" -e -f -u "$D/image.hex" > "$P.run$k.flash.txt" 2>&1
  tail -1 "$P.run$k.flash.txt"
  wait $L; echo "run $k capture exit $?"
done
