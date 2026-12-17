#!/bin/bash
# Three proof runs of host/cherry_check.py: run 1 after a reflash, runs 2 and 3 after a pulse on the reset line.
# Usage: host/run3.sh <image> <probe serial> <log prefix>   (logs go to logs/<prefix>-run1.txt ...)
# The device's USB serial string (the chip's trace id) and the port name are replaced by placeholders in the logs.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; IMG="$1"; PROBE="$2"; P="$3"; mkdir -p "$HERE/../logs"
scrub() { sed -E 's/serial [0-9A-F]{8}/serial <USB serial>/; s#/dev/cu\.usbmodem[0-9A-F]+#<port>#'; }
python3 "$HERE/cherry_check.py" --flash "$IMG" --probe "$PROBE" 2>&1 | scrub > "$HERE/../logs/$P-run1.txt"; r1=${PIPESTATUS[0]}
sleep 2
python3 "$HERE/cherry_check.py" --reset --probe "$PROBE" 2>&1 | scrub > "$HERE/../logs/$P-run2.txt"; r2=${PIPESTATUS[0]}
sleep 2
python3 "$HERE/cherry_check.py" --reset --probe "$PROBE" 2>&1 | scrub > "$HERE/../logs/$P-run3.txt"; r3=${PIPESTATUS[0]}
echo "exit codes: $r1 $r2 $r3"; grep -h "RESULT\|enumeration" "$HERE/../logs/$P-run"*.txt
