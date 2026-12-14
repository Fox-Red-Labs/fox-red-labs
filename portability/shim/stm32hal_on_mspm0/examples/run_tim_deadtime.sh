#!/bin/bash
# The dead time, break and inverted-complementary check on one board: builds test/tim_deadtime_check.c, then flashes and captures it <runs> times (default 3) under the probe lock.
# Needs nothing wired for D1 to D9 (software-raised fault; the pads are read back through their own inputs on the routed boards G3519 and L2228; the G5187 has no timer routes, so D7 and D9 skip).
# D10 (the pad itself raises the fault) needs one wire from the break pad to a ground pin: WIRE=1 turns it on and the pad is printed first ("DTIME note break_pad"). A scope or logic analyzer on the
# CCP and CMPL pads is the only way to see the gap itself (see the test header). Prints the first round's "DTIME" lines first; exit status 0 when every run's first round ended with fail=0
# and the board's pass count (routed boards 11 pass 1 skip, the G5187 9 pass 3 skip; 12 pass with WIRE=1 on a routed board), 1 when a check failed, 2 when the build, flash or capture failed. Back the board up first (frl backup).
#   run_tim_deadtime.sh <board> [runs] [log-folder]     boards: mspm0g3519 mspm0g5187 mspm0l2228 (PROBE and CONSOLE from the environment, or looked up)
# Expectation: port/EXPECTATION-equivalents-2026-12-11.txt
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; . "$HERE/runlib.sh"
export BOARD="${1:?board: mspm0g3519, mspm0g5187 or mspm0l2228}"; RUNS="${2:-3}"; . "$HERE/examples/kick_env.sh" "$BOARD" || exit 2
case "$RUNS" in ''|*[!0-9]*|0) echo "$(basename "$0"): runs must be a number, 1 or more" >&2; exit 2;; esac
LOGD="${3:-$HERE/logs/$BOARD}"; mkdir -p "$LOGD"
[ -n "${FRL_LOCK_HELD:-}" ] || exec python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" -- "$0" "$@"
MADE=""; [ -n "${OUT:-}" ] || { OUT="$(mktemp -d "${TMPDIR:-/tmp}/fr-tim_deadtime.XXXXXX")"; MADE=1; }; export OUT
XF=(-DUSE_HAL_DRIVER); WANT="pass=11 fail=0 skip=1"
[ -n "${WIRE:-}" ] && { XF+=(-DFT_WIRE_FAULT_GND=1); WANT="pass=12 fail=0 skip=0"; }
case "$BOARD" in
  mspm0g5187) XF+=(-DFR_BREAK_FAULT_N=0 -DFT_FAULT_CM=IOMUX_PINCM3 -DFT_FAULT_PF=IOMUX_PINCM3_PF_TIMA_FAULT0); WANT="pass=9 fail=0 skip=3";;   # no timer routes: PA28 is the fault pad, the test places it
  *) PM="$OUT/tim_deadtime_pinmap"; rm -rf "$PM"; mkdir -p "$PM"
     python3 - "$HERE" "$BOARD" "$PM" <<'PY' || exit 2
import sys, os
here, board, out = sys.argv[1:4]
sys.path.insert(0, os.path.join(here, "cubemx"))
import ioc2ti
res, *_ = ioc2ti.convert(os.path.join(here, "test", "tim_deadtime.ioc"), board, out, "tim_deadtime", vcp="USART1")
t8 = [r for r in res["tim_routes"] if r["st"] == "TIM8"][0]
print("pin map: %s; TIM8 on %s; CH1N %s; break pad %s" % (res["status"], t8["block"], [(p[1], p[3]) for p in t8.get("cmpl", [])], t8.get("brk")))
PY
     XF+=(-DFR_ST_PINMAP "-I$PM");;
esac
build_or_die tim_deadtime_check "$SYSCFG" "$HERE/test/tim_deadtime_check.c" "${XF[@]}" >&2 || exit 2
BAD=0
for i in $(seq 1 "$RUNS"); do
  LOG="$LOGD/tim_deadtime-run$i.log"
  "$HERE/run.sh" "$OUT/tim_deadtime_check/tim_deadtime_check.out" "$LOG" 10 > /dev/null 2>&1 || { echo "RUN FAILED: see $LOG.flash" >&2; exit 2; }
  after_flash "$LOG" | LC_ALL=C awk '/DTIME/{print "run '"$i"': " $0} /DTIME DONE/{exit}' | sed -E 's/^(run [0-9]+: )\[ *[0-9.]+\] /\1/'
  done_ok "$LOG" "DTIME DONE" "$WANT" || BAD=1
done
[ -n "$MADE" ] && rm -rf "${OUT:?}"
exit $BAD
