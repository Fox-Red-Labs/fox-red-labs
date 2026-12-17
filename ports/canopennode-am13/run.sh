#!/bin/bash
# run.sh <probe serial> <python with pyserial> <log file>: reset the board with the probe, then run the host script against the console and write the log.
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
XR="${XDS110RESET:-$(dirname "$(python3 "$REPO/tools/frl/toolpath.py" xdsdfu)")/xds110reset}"   # xds110reset sits beside xdsdfu
[ -n "$XR" ] && "$XR" -a toggle -d 100 -s "$1" > /dev/null 2>&1
sleep 2
"$2" -u "$REPO/ports/canopennode/host/canopen_test.py" --port "/dev/cu.usbmodem${1}1" > "$3" 2>&1
tail -1 "$3"
