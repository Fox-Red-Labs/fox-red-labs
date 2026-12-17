#!/bin/bash
# runone.sh <build dir> <probe serial> <seconds>: flash a Zephyr build with frl flash, capture the console from reset, print it.
set -u
B="$1"; S="$2"; N="${3:-8}"; HERE="$(cd "$(dirname "$0")" && pwd)"
PY="${PY:-python3}"   # a Python with pyserial; set PY to your venv's python3 if needed
python3 "$HERE/../../../tools/frl/frl.py" flash --board "${FRL_BOARD:-mspm33c321a}" --image "$B/zephyr/zephyr.elf" --probe "$S" 2>&1 | tail -2
"$PY" "$HERE/cap.py" "/dev/cu.usbmodem${S}1" "$N" > "${TMPDIR:-/tmp}/runone-$S.txt" &
sleep 1.5
/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xds110reset -s "$S" -a toggle -d 200 >/dev/null 2>&1
wait; cat "${TMPDIR:-/tmp}/runone-$S.txt"
