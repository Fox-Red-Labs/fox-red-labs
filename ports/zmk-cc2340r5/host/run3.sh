#!/bin/bash
# Three runs: scan for "FRL ZMK", then connect, list GATT, read Battery and Device Information.
# Also saves the Mac's own Bluetooth log lines for each run (LE link up time, HID detection, pairing request and its outcome).
#   host/run3.sh <board address>   the address a Bluetooth scan shows for the board
#   (needs the venv with bleak; the board running the image from out/). The address is masked as <board address> in the saved logs.
set -u
ADDR=${1:?usage: run3.sh <board address>}
HERE="$(cd "$(dirname "$0")" && pwd)"; L="$HERE/../logs"
for n in 1 2 3; do
  S=$(date '+%Y-%m-%d %H:%M:%S')
  { python3 "$HERE/zmk_check.py" scan 25; python3 "$HERE/zmk_check.py" gatt; } > "$L/run$n.txt" 2>&1
  log show --start "$S" --predicate 'process == "bluetoothd"' --info 2>/dev/null \
   | grep -E "Connecting device .*Python|Outgoing LE Connection complete.*$ADDR|LE HID connection complete|Just Works|smpPairingCompleted|Pairing failed" \
   | sed -E "s/$ADDR/<board address>/Ig" | sed -E 's/^[0-9-]+ ([0-9:.]{12})[0-9]*-0500 .*bluetoothd: /\1 /' | cut -c1-170 > "$L/run$n-macos.txt"
  echo "run $n: $(grep -c 'reads ok' "$L/run$n.txt") gatt ok; $(grep -c 'Just Works' "$L/run$n-macos.txt") pairing request"
done
