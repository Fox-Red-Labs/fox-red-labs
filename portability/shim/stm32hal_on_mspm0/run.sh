#!/bin/bash
# Flash an image to the LP-MSPM0G3507 and capture its console to a log. Back the board up first (frl backup).
#   run.sh <image.out> <log> [seconds]   env: PROBE (default MG350001), CONSOLE (default /dev/cu.usbmodemMG3500011)
set -u
REPO="$(cd "$(dirname "$0")/../../.." && pwd)"; PROBE="${PROBE:-MG350001}"; CONSOLE="${CONSOLE:-/dev/cu.usbmodemMG3500011}"
rm -f "$2"
python3 "$REPO/am62l-evm/tools/capture.py" "$CONSOLE" 115200 "$2" & CAP=$!
sleep 1
python3 "$REPO/tools/frl/frl.py" flash --board mspm0g3507 --image "$1" --probe "$PROBE" > "$2.flash" 2>&1
sleep "${3:-14}"; kill $CAP 2>/dev/null; wait $CAP 2>/dev/null
cat "$2"
