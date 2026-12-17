#!/bin/bash
# One proof run: read the flash, update, read the flash again, compare with the model, listen for the new application.
#   PROBE=<probe serial> PY=<python with pyserial> bash proof.sh <name> <boot table .txt> [fkhost options]     logs go to logs/<name>-*.txt
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; PROBE="${PROBE:?set PROBE}"; PY="${PY:-python3}"; PORT="${PORT:-/dev/cu.usbmodem${PROBE}1}"
N="$1"; TABLE="$2"; shift 2; L="$HERE/logs/$N"; mkdir -p "$HERE/logs" "$HERE/out/runs"; R="$HERE/out/runs"
bash "$HERE/readback.sh" "$R/$N-before.bin" > "$L-readback-before.txt" 2>&1
bash "$HERE/update.sh" "$TABLE" "$L-update.txt" "$@" > /dev/null 2>&1; echo "host exit $?" | tee -a "$L-update.txt"
bash "$HERE/readback.sh" "$R/$N-after.bin" reset > "$L-readback-after.txt" 2>&1
"$PY" "$HERE/host/compare_flash.py" "$R/$N-before.bin" "$R/$N-after.bin" "$TABLE" | tee "$L-compare.txt"
sleep 3; "$PY" "$HERE/host/listen.py" "$PORT" 4 "$L-serial.txt" | tee -a "$L-serial-summary.txt"
