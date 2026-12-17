#!/bin/bash
# The whole proof: flash read before, build, load into RAM, 3 sweeps, stream runs, interrupt-cost runs x3, flash read after (compare with the backup), reset.
#   PROBE=<probe serial> PY=<python with pyserial, numpy, matplotlib> BACKUP=<backup folder from frl backup> bash proof.sh
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; PROBE="${PROBE:?set PROBE}"; PY="${PY:-python3}"; BACKUP="${BACKUP:?set BACKUP to the folder frl backup printed}"
PORT="${PORT:-/dev/cu.usbmodem${PROBE}1}"; L="$HERE/logs"; R="$HERE/out/runs"; mkdir -p "$L" "$R"; cd "$HERE/host"
bash "$HERE/readback.sh" "$R/before.bin" > "$L/readback-before.txt" 2>&1
cmp "$R/before.bin" "$BACKUP/main-flash.bin" > "$L/compare-before.txt" 2>&1 && echo "flash before the run equals the backup (cmp, $(stat -f %z "$R/before.bin") bytes)" | tee -a "$L/compare-before.txt"
bash "$HERE/build.sh" > "$L/build-summary.txt" 2>&1
PROBE="$PROBE" bash "$HERE/load.sh" > "$L/load.txt" 2>&1 || exit 2
sleep 2; "$PY" -c "import chip,sys;c=chip.Chip('$PORT');print(c.info())" > "$L/info.txt"
for i in 1 2 3; do "$PY" sweep.py "$PORT" "$L/sweep-run$i" > "$L/sweep-run$i-stdout.txt" 2>&1; echo "sweep run $i exit $?"; done
"$PY" stream.py "$PORT" stream "$L/stream-dec14-run1" --dec 14 --seconds 60 > /dev/null 2>&1; echo "stream dec 14 run 1 exit $?"
"$PY" stream.py "$PORT" stream "$L/stream-dec14-run2" --dec 14 --seconds 60 > /dev/null 2>&1; echo "stream dec 14 run 2 exit $?"
"$PY" stream.py "$PORT" stream "$L/stream-dec14-run3-300s" --dec 14 --seconds 300 --fit > /dev/null 2>&1; echo "stream dec 14 run 3 (300 s) exit $?"
"$PY" stream.py "$PORT" stream "$L/stream-dec16" --dec 16 --seconds 30 > /dev/null 2>&1; echo "stream dec 16 exit $?"
"$PY" stream.py "$PORT" stream "$L/stream-dec13" --dec 13 --seconds 30 > /dev/null 2>&1; echo "stream dec 13 exit $? (expected 1: past the line's capacity)"
for i in 1 2 3; do "$PY" stream.py "$PORT" cpu "$L/cpu-run$i" --seconds 5 > /dev/null 2>&1; echo "cpu run $i exit $?"; done
bash "$HERE/readback.sh" "$R/after.bin" reset > "$L/readback-after.txt" 2>&1
cmp "$R/after.bin" "$BACKUP/main-flash.bin" > "$L/compare-after.txt" 2>&1 && echo "flash after the run equals the backup (cmp, $(stat -f %z "$R/after.bin") bytes); chip reset into the flash image" | tee -a "$L/compare-after.txt"
