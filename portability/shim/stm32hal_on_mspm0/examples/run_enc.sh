#!/bin/bash
# The encoder-mode check on one board: builds test/enc_check.c (with a one-route pin map where the board needs one), then flashes and captures it <runs> times (default 3) under the probe lock.
# Needs two jumper wires and no instrument: PA12 to the timer's CCP0 pad and PA13 to its CCP1 pad (LP-MSPM0L2228 and LP-MSPM0G3507: PA29 and PA30; LP-MSPM0G3519: PB29 and PB30). Confirm the pads on the
# LaunchPad header first (test/enc_check.c). Prints the "ENC" lines of the first round of each run; exit status 0 when every run's first round ended "ENC DONE pass=<n> fail=0" with n = 8
# (7 on the LP-MSPM0G3507, which has no update callback on TIMG8), 1 when a check failed, 2 when the build, flash or capture failed. Back the board up first (frl backup).
#   run_enc.sh <board> [runs] [log-folder]     boards: mspm0g3507 mspm0g3519 mspm0l2228 (PROBE and CONSOLE from the environment, or the probes named in this script)
# Expectation: port/EXPECTATION-encoder-injected-2026-12-11.txt
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; . "$HERE/runlib.sh"
export BOARD="${1:?board: mspm0g3507, mspm0g3519 or mspm0l2228}"; RUNS="${2:-3}"; LOGD="${3:-$HERE/logs/$BOARD}"; mkdir -p "$LOGD"
case "$RUNS" in ''|*[!0-9]*|0) echo "$(basename "$0"): runs must be a number, 1 or more" >&2; exit 2;; esac
case "$BOARD" in
  mspm0g3507) : "${PROBE:=MG350001}"; SYSCFG="$HERE/test/selftest.syscfg"; WANT=7; MAP=(-DFR_ST_PINMAP "-I$HERE/test/enc_pinmap_g3507");;
  mspm0g3519) : "${PROBE:=MG000001}"; SYSCFG="$HERE/boards/$BOARD/selftest.syscfg"; WANT=8; MAP=(-DFR_ST_PINMAP "-I$HERE/test/enc_pinmap_g3519");;
  mspm0l2228) : "${PROBE:=ML220001}"; SYSCFG="$HERE/boards/$BOARD/selftest.syscfg"; WANT=8; MAP=();;
  *) echo "board $BOARD has no encoder timer test" >&2; exit 2;;
esac
export PROBE CONSOLE="${CONSOLE:-/dev/cu.usbmodem${PROBE}1}" SYSCFG
[ -n "${FRL_LOCK_HELD:-}" ] || exec python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" -- "$0" "$@"
MADE=""; [ -n "${OUT:-}" ] || { OUT="$(mktemp -d "${TMPDIR:-/tmp}/fr-enc.XXXXXX")"; MADE=1; }; export OUT
build_or_die enc_check "$SYSCFG" "$HERE/test/enc_check.c" -DUSE_HAL_DRIVER ${MAP[@]+"${MAP[@]}"} >&2 || exit 2
BAD=0
for i in $(seq 1 "$RUNS"); do
  LOG="$LOGD/enc-run$i.log"
  "$HERE/run.sh" "$OUT/enc_check/enc_check.out" "$LOG" 12 > /dev/null 2>&1 || { echo "RUN FAILED: see $LOG.flash" >&2; exit 2; }
  after_flash "$LOG" | LC_ALL=C awk '/ENC/{print "run '"$i"': " $0} /ENC DONE/{exit}' | sed -E 's/^(run [0-9]+: )\[ *[0-9.]+\] /\1/'
  done_ok "$LOG" "ENC DONE" "pass=$WANT fail=0" || BAD=1
done
[ -n "$MADE" ] && rm -rf "${OUT:?}"
exit $BAD
