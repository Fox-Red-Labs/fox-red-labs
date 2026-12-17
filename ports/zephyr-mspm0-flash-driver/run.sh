#!/bin/bash
# Write one image to a board with tools/frl, reset it, and capture the console with the port held open.
#   run.sh <board id> <probe serial> <image.elf> <log> [capture seconds=12] [resets=0]
# With resets=N the board is reset N more times after the first run, each capture appended to the log under a marker line.
# Variables: RESET_CMD (a full reset command, for boards OpenOCD cannot reset), else OCD (xPack OpenOCD folder), CFG (the board's OpenOCD config from the tree), WS not needed here.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$HERE/../.."
BOARD="$1"; PROBE="$2"; IMG="$3"; LOG="$4"; SECS="${5:-12}"; RESETS="${6:-0}"
OCD="${OCD:-}"; CFG="${CFG:-}"; PORT="${PORT:-/dev/cu.usbmodem${PROBE}1}"
reset() { if [ -n "${RESET_CMD:-}" ]; then python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" --op zfd-reset -- $RESET_CMD >/dev/null 2>&1; return; fi; python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" --op zfd-reset -- "$OCD/bin/openocd" -s "$OCD/openocd/scripts" \
  -c "adapter serial $PROBE" -f "$CFG" -c init -c mspm0_board_reset -c shutdown >/dev/null 2>&1; }
cap() { python3 "$REPO/am62l-evm/tools/capture.py" "$PORT" 115200 "$1" >/dev/null 2>&1 & CP=$!; echo $CP; }
rm -f "$LOG" "${LOG%.txt}.flash.txt"
python3 "$REPO/tools/frl/frl.py" flash --board "$BOARD" --image "$IMG" --probe "$PROBE" > "${LOG%.txt}.flash.txt" 2>&1
RC=$?
if [ $RC -ne 0 ]; then echo "first attempt exit $RC, retrying once" >> "${LOG%.txt}.flash.txt"; python3 "$REPO/tools/frl/frl.py" flash --board "$BOARD" --image "$IMG" --probe "$PROBE" >> "${LOG%.txt}.flash.txt" 2>&1; RC=$?; fi
echo "flash exit $RC" >> "${LOG%.txt}.flash.txt"
for n in $(seq 0 "$RESETS"); do
  T="$LOG.part$n"; rm -f "$T"
  python3 "$REPO/am62l-evm/tools/capture.py" "$PORT" 115200 "$T" >/dev/null 2>&1 & CP=$!
  sleep 1; reset; sleep "$SECS"; kill $CP 2>/dev/null; wait $CP 2>/dev/null
  echo "=== reset $((n+1)) ===" >> "$LOG"; cat "$T" >> "$LOG"; rm -f "$T"
done
