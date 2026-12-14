#!/bin/bash
# Flash an image to the LP-MSPM0G3507 and capture its console to a log. Back the board up first (frl backup).
#   run.sh <image.out> <log> [seconds]
#   env: BOARD (mspm0g3507 default, or mspm0g5187), PROBE and CONSOLE (the board's probe serial and its console port; both required),
#        BAUD (default 115200) and PARITY (N, O or E; default N) for programs that set their own serial format,
#        ALLOW_UNSTAMPED=1 to flash an image that was not built by build.sh or a runner (it still needs to exist),
#        NOVERIFY=1 to flash without the read-back verify (a program that prints once at boot), RAW=<file> for every byte read
set -uo pipefail
# Exit status: 0 only when the image is the one its build stamped and the flash succeeded (frl reads the flash back; the NOVERIFY path checks the sizes DSLite loaded
# against the image). 2 image proof failed, 3 flash failed. The console log is kept either way. Nothing here prints the home folder: .flash logs go through a scrub.
REPO="$(cd "$(dirname "$0")/../../.." && pwd)"; HERE="$(cd "$(dirname "$0")" && pwd)"; BOARD="${BOARD:-mspm0g3507}"
: "${PROBE:?set PROBE to your probe serial, as python3 tools/frl/frl.py detect prints it}"
: "${CONSOLE:?set CONSOLE to the board console port, for example /dev/cu.usbmodem<serial>1}"
[ -f "$1" ] || { echo "no image $1 (the build failed or did not run)" >&2; exit 2; }
SCRUB() { sed -E 's#/Users/[^/]+/#~/#g'; }
rm -f "$2" "$2.flash"
BUSY="$(lsof -t "$CONSOLE" 2>/dev/null | head -1)"; [ -n "$BUSY" ] && { echo "run.sh: $CONSOLE is held by process $BUSY (a capture left from an earlier run?); a second reader would take half the bytes. Stop it by its PID and run again." >&2; exit 1; }
PROOF="$(python3 "$HERE/image_proof.py" check "$1" 2>&1)" || { echo "$PROOF" >&2; echo "$PROOF" | SCRUB > "$2.flash"; exit 2; }
CAP=""; trap '[ -n "$CAP" ] && kill $CAP 2>/dev/null; true' EXIT
python3 "$HERE/capture.py" "$CONSOLE" "${BAUD:-115200}" "$2" "${PARITY:-N}" ${RAW:+"$RAW"} & CAP=$!
sleep 1
echo "$PROOF" | SCRUB > "$2.flash"
echo "# flash tool started" >> "$2"   # written by the shell just before the flash tool; examples/logcut.py explains the cut
if [ -n "${NOVERIFY:-}" ]; then   # programs that print once at boot: a read-back verify halts the CPU and garbles that print, so flash without it
  CCXML="$REPO/$BOARD/$(ls "$REPO/$BOARD" | grep -m1 "_$PROBE.ccxml")"
  "${DSLITE:-/Applications/ti/uniflash_9.6.0/dslite.sh}" --mode flash -c "$CCXML" -e -f -u "$1" 2>&1 | LC_ALL=C awk -v L="$2" '{print; fflush()} !d && /^Loading Program:/{d=1; print "# flash tool programming (DSLite has the core halted and is loading)" >> L; close(L)}' | sed "s#$REPO#<repo>#g; s#$(dirname "$1")#<out>#g" | SCRUB >> "$2.flash"; RC=${PIPESTATUS[0]}
  if [ "$RC" -eq 0 ] && grep -qE '^(fatal|Failed):' "$2.flash"; then RC=1; fi
  if [ "$RC" -eq 0 ]; then python3 "$HERE/image_proof.py" loads "$1" "$2.flash" >> "$2.flash" 2>&1 || RC=2; fi
else
  python3 "$HERE/examples/flashmark.py" "$2" "$1" & MARK=$!   # writes the "programming" marker when frl's OpenOCD (or DSLite) starts on this image
  python3 "$REPO/tools/frl/frl.py" flash --board "$BOARD" --image "$1" --probe "$PROBE" 2>&1 | SCRUB >> "$2.flash"; RC=${PIPESTATUS[0]}
  kill $MARK 2>/dev/null; wait $MARK 2>/dev/null
  if [ "$RC" -eq 0 ] && ! grep -q '^OK: programmed and read back' "$2.flash"; then RC=1; fi
fi
if [ "$RC" -ne 0 ]; then echo "flash FAILED (status $RC), see $2.flash" >&2; tail -3 "$2.flash" >&2; kill $CAP 2>/dev/null; wait $CAP 2>/dev/null; CAP=""; exit 3; fi
echo "# flash tool returned. The capture opens before the flash, so the first lines are the image that was on the board before; the new program may already have started above this line (it resets during the verify, and this marker is written by the shell, so a line the new program printed in the same moment can sit just before or after it)" >> "$2"
sleep "${3:-14}"; kill $CAP 2>/dev/null; wait $CAP 2>/dev/null; CAP=""
cat "$2"
