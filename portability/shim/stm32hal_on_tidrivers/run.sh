#!/bin/bash
# Flash an image to an LP-EM-CC2755P10 and capture its console (the XDS110 backchannel UART) to a log. Back the board up first (frl backup).
#   run.sh <image.out|.hex> <log> [seconds]
#   env: PROBE and CONSOLE (the probe serial as python3 tools/frl/frl.py detect prints it, and the console port), BOARD (cc2755p10), BAUD (115200),
#        CAPFIRST=1 starts the capture before the flash (to see a boot print). The flash is never interrupted: no timeout is wrapped round it.
set -u -o pipefail
REPO="$(cd "$(dirname "$0")/../../.." && pwd)"; HERE="$(cd "$(dirname "$0")" && pwd)"; BOARD="${BOARD:-cc2755p10}"
: "${PROBE:?set PROBE to your probe serial, as python3 tools/frl/frl.py detect prints it}"
: "${CONSOLE:?set CONSOLE to the board console port, for example /dev/cu.usbmodem<serial>4}"
rm -f "$2"
python3 "$HERE/host_echo.py" "$CONSOLE" "${BAUD:-115200}" "$2" & CAP=$!
trap 'kill $CAP 2>/dev/null' EXIT                                   # the capture never outlives this script, however it ends
sleep 1
# the debugger's cache line carries the home folder: scrub it from the saved flash log; keep frl's own exit status
python3 "$REPO/tools/frl/frl.py" flash --board "$BOARD" --image "$1" --probe "$PROBE" 2>&1 | sed -E -e 's#/Users/[^/]+/#~/#g' -e "s#$PROBE#<probe>#g" > "$2.flash"; RC=${PIPESTATUS[0]}
sleep "${3:-14}"; kill $CAP 2>/dev/null; wait $CAP 2>/dev/null
cat "$2"
[ "$RC" = 0 ] || echo "run.sh: frl flash exited $RC (see $2.flash): the capture above may be from the image that was already on the board" >&2
exit "$RC"
