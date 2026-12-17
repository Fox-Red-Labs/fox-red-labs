#!/bin/bash
# Build, check the image with preflight, write it to the F2800137 on the probe named in PROBE (main flash, normal program path, read back and compared), then capture one run.
#   PROBE=<probe serial> bash flash_run.sh <log file>      e.g. logs/run1.txt   (needs pyserial in /usr/bin/python3 or PY=<python with pyserial>)
# Env: NOPATCH=1 builds and runs the stock library (control; output goes to out-stock). NOBUILD=1 and NOFLASH=1 skip those steps.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; PROBE="${PROBE:?set PROBE to the serial of your XDS110 probe (frl detect lists it)}"
PORT="${PORT:-/dev/cu.usbmodem${PROBE}1}"; PY="${PY:-/usr/bin/python3}"
CCS="$(ls -d /Applications/ti/ccs*/ccs | tail -1)"
O="$HERE/out"; [ "${NOPATCH:-0}" = 1 ] && O="$HERE/out-stock"
[ "${NOBUILD:-0}" = 1 ] || { OUT="$O" bash "$HERE/build.sh" | grep -E "BUILD|flash_used" ; bash "$HERE/mkraw.sh" "$O" ; }
if [ "${NOFLASH:-0}" != 1 ]; then
  python3 "$REPO/tools/preflight_image.py" f2800137 "$O/nanopb.out" > "$O/preflight.txt" 2>&1; rc=$?; tail -1 "$O/preflight.txt"
  [ $rc = 2 ] && { echo "preflight REFUSED the image: not flashing"; exit 2; }
  FRL_PROBE=$PROBE "$CCS/scripting/run.sh" "$HERE/host/flash.js" "$O/nanopb-raw.bin" "$O/readback.bin" 2>&1 | grep -E "verifyBinaryProgram|programmed"
  cmp "$O/nanopb-raw.bin" "$O/readback.bin" && echo "readback equal to image"
fi
"$PY" "$HERE/host/capture.py" "$PORT" $PROBE "${1:-$O/run.txt}"
