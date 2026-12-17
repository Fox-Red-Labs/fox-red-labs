#!/bin/bash
# Build a suite, write it to the F2800137 on the probe named in PROBE (main flash, normal program path, read back and compared), then capture N runs (a reset each).
#   PROBE=<probe serial> [SUITE=suite_check] [PATCH=1] [RUNS=3] bash flash_run.sh <log prefix>     e.g. logs/run   -> logs/run1-<suite>.txt ...
# NOBUILD=1 reuses the build, NOFLASH=1 only captures. Needs pyserial in PY (default /usr/bin/python3).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; PROBE="${PROBE:?set PROBE to the serial of your XDS110 probe (frl detect lists it)}"
SUITE="${SUITE:-suite_check}"; RUNG="${RUNG:-default}"; NAME="$SUITE-$RUNG${PATCH:+-patched}"; W="$HERE/out/$NAME"
PORT="${PORT:-/dev/cu.usbmodem${PROBE}1}"; PY="${PY:-/usr/bin/python3}"
CCS="$(ls -d /Applications/ti/ccs*/ccs | tail -1)"
PRE="${1:-$HERE/out/run}"; LN="$SUITE"; [ "$RUNG" = default ] || LN="$SUITE-$RUNG"   # log names: <prefix><n>-<suite>[-<rung>].txt
[ "${NOBUILD:-0}" = 1 ] || { bash "$HERE/build.sh" | grep -E "BUILD|flash_words"; bash "$HERE/mkraw.sh" "$W"; }
if [ "${NOFLASH:-0}" != 1 ]; then
  python3 "$HERE/../../tools/preflight_image.py" f2800137 "$W/unity.out" > "$W/preflight.txt" 2>&1; rc=$?; cat "$W/preflight.txt" | tail -5
  [ $rc = 2 ] && { echo "preflight REFUSED the image: not flashing"; exit 2; }
  FRL_PROBE=$PROBE "$CCS/scripting/run.sh" "$HERE/host/flash.js" "$W/unity-raw.bin" "$W/readback.bin" 2>&1 | grep -E "verifyBinaryProgram|programmed"
  cmp "$W/unity-raw.bin" "$W/readback.bin" && echo "readback equal to image"
fi
for n in $(seq 1 "${RUNS:-3}"); do "$PY" "$HERE/host/capture.py" "$PORT" $PROBE "$PRE$n-$LN.txt"; done
