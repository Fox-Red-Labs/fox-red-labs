#!/bin/bash
# run.sh <probe serial> <python with pyserial> <log file>: hold the console port open, make the chip reset itself, write what the image prints during the next boot to the log.
HERE="$(cd "$(dirname "$0")" && pwd)"
[ -n "${1:-}" ] && [ -n "${2:-}" ] && [ -n "${3:-}" ] || { echo "usage: run.sh <probe serial> <python with pyserial> <log file>" >&2; exit 2; }
"$2" -u "$HERE/host/capture.py" --port "/dev/cu.usbmodem${1}1" > "$3" 2>&1
tail -3 "$3"
