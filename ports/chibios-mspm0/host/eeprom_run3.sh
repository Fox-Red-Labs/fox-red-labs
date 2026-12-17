#!/bin/bash
# eeprom_run3.sh <probe serial> [runs]: after the EEPROM image is flashed, resets the board and logs one complete boot, `runs` times (default 3).
# The first boot after a flash finds earlier data only if an older run left it; boots 2 and 3 must find and verify what the previous boot wrote.
S=${1:?probe serial}; N=${2:-3}; HERE="$(cd "$(dirname "$0")" && pwd)"; mkdir -p "$HERE/../logs"
for i in $(seq 1 "$N"); do
  ${PYTHON:-python3} "$HERE/capture.py" --port "/dev/cu.usbmodem${S}1" --probe "$S" --seconds 120 --boot "CHIBIOS EEPROM BOOT" --done "EEPROM DONE" \
    | sed "s/$S/<probe serial>/g" > "$HERE/../logs/eeprom-run$i.txt"
  grep -E "EE (INIT|FRESH|VERIFY|PERSIST|WRITE DONE|RELOAD|RESULT)" "$HERE/../logs/eeprom-run$i.txt"
done
