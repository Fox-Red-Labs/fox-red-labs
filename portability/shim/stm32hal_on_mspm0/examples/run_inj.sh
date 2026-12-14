#!/bin/bash
# The injected-ADC check on one board: builds test/inj_check.c, then flashes and captures it <runs> times (default 3) under the probe lock.
# No wire and no host bytes: the ADC reads its temperature channel and counts conversions against the timer. Prints the first round's "INJ" lines of each run; exit status 0 when every run's
# first round ended "INJ DONE pass=9 fail=0" (pass=1 on the LP-MSPM0G5187, which refuses the config call), 1 when a check failed, 2 when the build, flash or capture failed. Back the board up first (frl backup).
#   run_inj.sh <board> [runs] [log-folder]     boards: mspm0g3519 mspm0g5187 mspm0l2228 (PROBE and CONSOLE from the environment, or looked up)
# Expectation: port/EXPECTATION-encoder-injected-2026-12-11.txt
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; . "$HERE/runlib.sh"
export BOARD="${1:?board: mspm0g3519, mspm0g5187 or mspm0l2228}"; RUNS="${2:-3}"; . "$HERE/examples/kick_env.sh" "$BOARD" || exit 2
case "$RUNS" in ''|*[!0-9]*|0) echo "$(basename "$0"): runs must be a number, 1 or more" >&2; exit 2;; esac
WANT=9; [ "$BOARD" = mspm0g5187 ] && WANT=1
LOGD="${3:-$HERE/logs/$BOARD}"; mkdir -p "$LOGD"
[ -n "${FRL_LOCK_HELD:-}" ] || exec python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" -- "$0" "$@"
MADE=""; [ -n "${OUT:-}" ] || { OUT="$(mktemp -d "${TMPDIR:-/tmp}/fr-inj.XXXXXX")"; MADE=1; }; export OUT
build_or_die inj_check "$SYSCFG" "$HERE/test/inj_check.c" -DUSE_HAL_DRIVER >&2 || exit 2
BAD=0
for i in $(seq 1 "$RUNS"); do
  LOG="$LOGD/inj-run$i.log"
  "$HERE/run.sh" "$OUT/inj_check/inj_check.out" "$LOG" 10 > /dev/null 2>&1 || { echo "RUN FAILED: see $LOG.flash" >&2; exit 2; }
  after_flash "$LOG" | LC_ALL=C awk '/INJ/{print "run '"$i"': " $0} /INJ DONE/{exit}' | sed -E 's/^(run [0-9]+: )\[ *[0-9.]+\] /\1/'
  done_ok "$LOG" "INJ DONE" "pass=$WANT fail=0" || BAD=1
done
[ -n "$MADE" ] && rm -rf "${OUT:?}"
exit $BAD
