#!/bin/bash
# run.sh <probe serial> <python with pyserial> <log prefix>: three runs of the RT test suite, then the 5.5-minute clock comparison.
# Each run: hold the console port open, make the chip reset itself with the byte 'R', log the next full run. Writes <prefix>1.txt .. <prefix>3.txt and <prefix>-clock.txt.
HERE="$(cd "$(dirname "$0")" && pwd)"
[ -n "${1:-}" ] && [ -n "${2:-}" ] && [ -n "${3:-}" ] || { echo "usage: run.sh <probe serial> <python with pyserial> <log prefix>" >&2; exit 2; }
for i in 1 2 3; do
  "$2" -u "$HERE/host/capture.py" --port "/dev/cu.usbmodem${1}1" > "$3$i.txt" 2>&1
  python3 "$HERE/host/parse_rt.py" "$3$i.txt" | head -1
done
"$2" -u "$HERE/host/clock.py" --port "/dev/cu.usbmodem${1}1" > "$3-clock.txt" 2>&1
tail -1 "$3-clock.txt"
