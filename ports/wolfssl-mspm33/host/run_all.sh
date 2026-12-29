#!/bin/bash
# Flash one image and capture three runs of wolfCrypt's test and benchmark, grading each.
#   PYTHON=<python with pyserial> host/run_all.sh <image.out> <probe serial> <name>      -> logs/<name>-run1.txt .. run3.txt and .json
# The probe's console is /dev/cu.usbmodem<serial>1. Needs the lock for the probe to be held by the caller.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; IMG="$1"; SER="$2"; NAME="$3"; PY="${PYTHON:-python3}"; L="$HERE/../logs"; mkdir -p "$L"
FLASH_LOG="$L/$NAME-flash.txt" "$HERE/flash.sh" "$IMG" "$SER" || exit 1
rc=0
# a run that dies because the probe left the USB bus (another program re-listed the hub) is repeated, up to 3 attempts
for r in 1 2 3; do
  for attempt in 1 2 3; do
    for w in $(seq 1 30); do [ -e "/dev/cu.usbmodem${SER}1" ] && break; python3 -c "import time;time.sleep(2)"; done
    "$PY" "$HERE/run.py" --port "/dev/cu.usbmodem${SER}1" --probe "$SER" --log "$L/$NAME-run$r.txt" --json "$L/$NAME-run$r.json" > "$L/$NAME-grade$r.txt" 2>&1 && break
    grep -q "SerialException" "$L/$NAME-grade$r.txt" || break
    echo "run $r attempt $attempt lost the serial port; again"
  done
  tail -1 "$L/$NAME-grade$r.txt" | grep -q "RUN OK" || rc=1
  tail -1 "$L/$NAME-grade$r.txt"
done
exit $rc
