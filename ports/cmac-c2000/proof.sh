#!/bin/bash
# Whole proof: flash read before (compare with the backup), build, then 3 separate RAM loads each followed by a serial check, flash read after.
#   PROBE=<probe serial> PY=<python with pyserial and cryptography> BACKUP=<folder holding main-flash.bin> bash proof.sh
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; PROBE="${PROBE:?set PROBE}"; PY="${PY:-python3}"; BACKUP="${BACKUP:?set BACKUP}"
PORT="${PORT:-/dev/cu.usbmodem${PROBE}1}"; L="$HERE/logs"; R="$HERE/out/runs"; mkdir -p "$L" "$R"
export PROBE
PROBE="$PROBE" bash "$HERE/readback.sh" "$R/before.bin" > "$L/readback-before.txt" 2>&1
cmp "$R/before.bin" "$BACKUP/main-flash.bin" > "$L/compare-before.txt" 2>&1 && echo "flash before the run equals the backup (cmp, $(stat -f %z "$R/before.bin") bytes)" | tee -a "$L/compare-before.txt"
sleep 2
bash "$HERE/build.sh" > "$L/build-summary.txt" 2>&1
for i in 1 2 3; do
  PROBE="$PROBE" bash "$HERE/load.sh" > "$L/load-run$i.txt" 2>&1 || { echo "load $i failed"; exit 2; }
  sleep 3
  "$PY" "$HERE/host/check.py" "$PORT" "$R/before.bin" "$L/run$i.txt" 2 | tail -2; sleep 2
done
PROBE="$PROBE" bash "$HERE/readback.sh" "$R/after.bin" reset > "$L/readback-after.txt" 2>&1
cmp "$R/after.bin" "$BACKUP/main-flash.bin" > "$L/compare-after.txt" 2>&1 && echo "flash after the run equals the backup (cmp, $(stat -f %z "$R/after.bin") bytes); chip reset into the flash image" | tee -a "$L/compare-after.txt"
