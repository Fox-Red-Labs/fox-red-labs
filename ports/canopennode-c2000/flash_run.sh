#!/bin/bash
# Build, write the image to the F2800137 on the probe named in PROBE (main flash, normal program path, read back and compared), then capture one run.
#   PROBE=<probe serial> bash flash_run.sh <log file>      e.g. logs/run1.txt   (needs pyserial in /usr/bin/python3 or PY=<python with pyserial>)
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; PROBE="${PROBE:?set PROBE to the serial of your XDS110 probe (frl detect lists it)}"
PORT="${PORT:-/dev/cu.usbmodem${PROBE}1}"; PY="${PY:-/usr/bin/python3}"
CCS="$(ls -d /Applications/ti/ccs*/ccs | tail -1)"
[ "${NOBUILD:-0}" = 1 ] || { bash "$HERE/build.sh" | grep -E "BUILD|flash_used" ; bash "$HERE/mkraw.sh" "$HERE/out" ; }
if [ "${NOFLASH:-0}" != 1 ]; then
  python3 "$REPO/tools/frl/lock.py" exec --serial $PROBE -- "$CCS/scripting/run.sh" "$REPO/c2000-launchpad/tools/c2kflashback.js" "$HERE/out/canopen-raw.bin" "$HERE/out/readback.bin" 2>&1 | grep -E "verifyBinaryProgram|programmed"
  cmp "$HERE/out/canopen-raw.bin" "$HERE/out/readback.bin" && echo "readback equal to image"
fi
"$PY" "$HERE/host/capture.py" "$PORT" $PROBE "${1:-$HERE/out/run.txt}"
