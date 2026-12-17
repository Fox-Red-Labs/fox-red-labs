#!/bin/bash
# Build, check the image with preflight, write the image to the F2800137 on the probe named in PROBE (main flash, normal program path, read back and compared), then capture one run.
#   PROBE=<probe serial> bash flash_run.sh <log file> [image file]   e.g. logs/run1.txt out/run1-image.bin   (needs pyserial in /usr/bin/python3 or PY=<python with pyserial>)
#   NOBUILD=1 skips the build, NOFLASH=1 skips the write (capture a fresh reset of the image already on the chip).
# CCStudio's scripting host is shared by every script on the Mac: when another script is running, the write waits for it (a second one answers 'Module Closed').
# The write is host/flash.js, which makes its own connection file from the probe serial.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; PROBE="${PROBE:?set PROBE to the serial of your XDS110 probe (frl detect lists it)}"
PORT="${PORT:-/dev/cu.usbmodem${PROBE}1}"; PY="${PY:-/usr/bin/python3}"
CCS="$(ls -d /Applications/ti/ccs*/ccs | tail -1)"
[ "${NOBUILD:-0}" = 1 ] || { bash "$HERE/build.sh" | grep -E "BUILD|flash_used" ; bash "$HERE/mkraw.sh" "$HERE/out" ; }
if [ "${NOFLASH:-0}" != 1 ]; then
  python3 "$REPO/tools/preflight_image.py" f2800137 "$HERE/out/lfs.out" > "$HERE/out/preflight.txt" 2>&1; rc=$?; tail -1 "$HERE/out/preflight.txt"
  [ $rc = 2 ] && { echo "preflight REFUSED the image: not flashing"; exit 2; }
  for try in 1 2 3 4 5 6; do
    while ps -axo command | grep -q "[s]cripting/launcher.mjs"; do sleep 3; done
    r="$(FRL_PROBE=$PROBE "$CCS/scripting/run.sh" "$HERE/host/flash.js" "$HERE/out/lfs-raw.bin" "$HERE/out/readback.bin" 2>&1 | grep -E "verifyBinaryProgram|programmed")"
    echo "$r"; echo "$r" | grep -q "verifyBinaryProgram: ok" && break
    echo "write attempt $try failed"; sleep 5
  done
  cmp "$HERE/out/lfs-raw.bin" "$HERE/out/readback.bin" && echo "readback equal to image"
fi
"$PY" "$HERE/host/capture.py" "$PORT" $PROBE "${1:-$HERE/out/run.txt}" ${2:-}
