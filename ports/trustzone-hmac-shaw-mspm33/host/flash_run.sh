#!/bin/bash
# Flash secure.out and ns.out from out-tz/ (main flash only, no NONMAIN) and capture one graded run.
#   host/flash_run.sh <probe serial> <run number>        python with pyserial: /usr/bin/python3 on the bench Mac
set -u
HERE="$(cd "$(dirname "$0")/.." && pwd)"; SER="$1"; N="$2"; REPO="$(cd "$HERE/../.." && pwd)"
DS="${DSLITE:?set DSLITE to the DSLite binary inside UniFlash 9.6.0 (deskdb/content/TICloudAgent/osx/ccs_base/DebugServer/bin/DSLite)}"
PY="${PYSERIAL_PYTHON:-/usr/bin/python3}"
if [ "${SKIP_FLASH:-0}" != 1 ]; then
  "$DS" flash -c "$REPO/mspm33c321a/MSPM33C321A_$SER.ccxml" -e -f -v "$HERE/out-tz/secure.out" "$HERE/out-tz/ns.out" > "$HERE/logs/flash-$N.raw" 2>&1 || { echo "flash failed"; tail -3 "$HERE/logs/flash-$N.raw"; exit 1; }
  grep -q "verification successful" "$HERE/logs/flash-$N.raw" || { echo "no verify line"; exit 1; }
  sleep 2
fi
"$PY" "$HERE/host/run.py" --port "/dev/cu.usbmodem${SER}1" --probe "$SER" --log "$HERE/logs/run$N.log"
