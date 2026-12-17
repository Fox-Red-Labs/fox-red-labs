#!/bin/bash
# The timer and ADC route check on one board: converts test/tim_adc_routes.ioc into a pin map for the board, builds test/tim_adc_routes_check.c against it, and
# flashes and captures it <runs> times (default 3) under the probe lock. Prints the "TAR" lines of each run and the count; exit status 0 when every run printed
# "TAR DONE" with fail=0 and every one of the 15 checks C1 to C15 appears once and passed or was skipped (skips are listed; a skip is not a pass), 1 when a check failed, 2 when the build, flash or capture failed.
#   run_tim_adc_routes.sh <board> [runs] [log-folder]     boards: mspm0g3507 mspm0g3519 mspm0l2228 (PROBE and CONSOLE from the environment, or the probes named in this script)
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; . "$HERE/runlib.sh"
export BOARD="${1:?board: mspm0g3507, mspm0g3519 or mspm0l2228}"; RUNS="${2:-3}"; LOGD="${3:-$HERE/logs/$BOARD}"; mkdir -p "$LOGD"; export OUT="${OUT:-$HERE/out}"
case "$RUNS" in ''|*[!0-9]*|0) echo "$(basename "$0"): runs must be a number, 1 or more" >&2; exit 2;; esac
case "$BOARD" in mspm0g3507) : "${PROBE:=PROBE017}"; SYSCFG="$HERE/test/selftest.syscfg";; mspm0g3519) : "${PROBE:=PROBE015}"; SYSCFG="$HERE/boards/$BOARD/selftest.syscfg";; mspm0l2228) : "${PROBE:=PROBE019}"; SYSCFG="$HERE/boards/$BOARD/selftest.syscfg";; *) echo "no route check for $BOARD" >&2; exit 2;; esac
export PROBE CONSOLE="${CONSOLE:-/dev/cu.usbmodem${PROBE}1}" SYSCFG
[ -n "${FRL_LOCK_HELD:-}" ] || exec python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" -- "$0" "$@"
PM="$OUT/tim_adc_routes_pinmap"; rm -rf "$PM"; mkdir -p "$PM"
python3 - "$HERE" "$BOARD" "$PM" <<'PY' || exit 2
import sys, os
here, board, out = sys.argv[1:4]
sys.path.insert(0, os.path.join(here, "cubemx"))
import ioc2ti
res, *_ = ioc2ti.convert(os.path.join(here, "test", "tim_adc_routes.ioc"), board, out, "tim_adc_routes", vcp="USART1")
print(f"pin map: {res['status']}, {len(res['mapped'])} mapped, {len(res['unmapped'])} not mapped, {len(res['tim_routes'])} timer routes, {len(res['adc_routes'])} ADC routes")
PY
build_or_die tim_adc_routes_check "$SYSCFG" "$HERE/test/tim_adc_routes_check.c" -DUSE_HAL_DRIVER -DFR_ST_PINMAP "-I$PM" >&2 || exit 2
cp "$PM/st_pinmap.h" "$LOGD/tim_adc_routes-st_pinmap.h"
BAD=0
for i in $(seq 1 "$RUNS"); do
  LOG="$LOGD/tim_adc_routes-run$i.log"
  "$HERE/run.sh" "$OUT/tim_adc_routes_check/tim_adc_routes_check.out" "$LOG" 12 > /dev/null 2>&1 || { echo "RUN FAILED: see $LOG.flash" >&2; exit 2; }
  G="$(python3 "$HERE/examples/check_tim_adc_routes.py" "$LOG")" || BAD=1; echo "$G" | grep -v "^   "
done
exit $BAD
