#!/bin/bash
# The timer-triggered ADC check on one board: builds test/tim_trgo_check.c, then flashes and captures it <runs> times (default 3) under the probe lock.
# No wire and no host bytes: the ADC reads its temperature channel and counts conversions against the timer. Prints the first round's "TRGO" lines of each run; exit status 0 when every run's
# first round ended "TRGO DONE pass=8 fail=0", 1 when a check failed, 2 when the build, flash or capture failed. Back the board up first (frl backup).
#   run_tim_trgo.sh <board> [runs] [log-folder]     boards: mspm0g3519 mspm0g5187 mspm0l2228 (PROBE and CONSOLE from the environment, or looked up)
# Expectation: port/EXPECTATION-trgo-deadtime-2026-12-11.txt
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; . "$HERE/runlib.sh"
export BOARD="${1:?board: mspm0g3519, mspm0g5187 or mspm0l2228}"; RUNS="${2:-3}"; . "$HERE/examples/kick_env.sh" "$BOARD" || exit 2
case "$RUNS" in ''|*[!0-9]*|0) echo "$(basename "$0"): runs must be a number, 1 or more" >&2; exit 2;; esac
LOGD="${3:-$HERE/logs/$BOARD}"; mkdir -p "$LOGD"
[ -n "${FRL_LOCK_HELD:-}" ] || exec python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" -- "$0" "$@"
MADE=""; [ -n "${OUT:-}" ] || { OUT="$(mktemp -d "${TMPDIR:-/tmp}/fr-tim_trgo.XXXXXX")"; MADE=1; }; export OUT
build_or_die tim_trgo_check "$SYSCFG" "$HERE/test/tim_trgo_check.c" -DUSE_HAL_DRIVER >&2 || exit 2
BAD=0
for i in $(seq 1 "$RUNS"); do
  LOG="$LOGD/tim_trgo-run$i.log"
  "$HERE/run.sh" "$OUT/tim_trgo_check/tim_trgo_check.out" "$LOG" 10 > /dev/null 2>&1 || { echo "RUN FAILED: see $LOG.flash" >&2; exit 2; }
  after_flash "$LOG" | LC_ALL=C awk '/TRGO/{print "run '"$i"': " $0} /TRGO DONE/{exit}' | sed -E 's/^(run [0-9]+: )\[ *[0-9.]+\] /\1/'
  done_ok "$LOG" "TRGO DONE" "pass=8 fail=0" || BAD=1
done
[ -n "$MADE" ] && rm -rf "${OUT:?}"
exit $BAD
