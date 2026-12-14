#!/bin/bash
# The VREFBUF and MSI PLL call check on one board: builds test/vrefbuf_check.c (as an STM32G4 source: -DSTM32G474xx), then flashes and captures it <runs> times (default 3) under the probe lock.
# Needs nothing wired and no host bytes: V1 to V8 read the chip's own temperature sensor against VDDA and against the 2.5 V reference (a meter on the VREF+ pad is optional). Prints the first round's "VBUF" lines of each run; exit status 0 when every run's
# first round ended "VBUF DONE pass=8 fail=0", 1 when a check failed, 2 when the build, flash or capture failed. Back the board up first (frl backup).
#   run_vrefbuf.sh <board> [runs] [log-folder]     boards: mspm0g3519 mspm0g5187 mspm0l2228 (PROBE and CONSOLE from the environment, or looked up)
# Expectation: port/EXPECTATION-equivalents-2026-12-11.txt
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; . "$HERE/runlib.sh"
export BOARD="${1:?board: mspm0g3519, mspm0g5187 or mspm0l2228}"; RUNS="${2:-3}"; . "$HERE/examples/kick_env.sh" "$BOARD" || exit 2
case "$RUNS" in ''|*[!0-9]*|0) echo "$(basename "$0"): runs must be a number, 1 or more" >&2; exit 2;; esac
LOGD="${3:-$HERE/logs/$BOARD}"; mkdir -p "$LOGD"
[ -n "${FRL_LOCK_HELD:-}" ] || exec python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" -- "$0" "$@"
MADE=""; [ -n "${OUT:-}" ] || { OUT="$(mktemp -d "${TMPDIR:-/tmp}/fr-vbuf.XXXXXX")"; MADE=1; }; export OUT
build_or_die vrefbuf_check "$SYSCFG" "$HERE/test/vrefbuf_check.c" -DUSE_HAL_DRIVER -DSTM32G474xx >&2 || exit 2
BAD=0
for i in $(seq 1 "$RUNS"); do
  LOG="$LOGD/vrefbuf-run$i.log"
  "$HERE/run.sh" "$OUT/vrefbuf_check/vrefbuf_check.out" "$LOG" 10 > /dev/null 2>&1 || { echo "RUN FAILED: see $LOG.flash" >&2; exit 2; }
  after_flash "$LOG" | LC_ALL=C awk '/VBUF/{print "run '"$i"': " $0} /VBUF DONE/{exit}' | LC_ALL=C sed -E 's/^(run [0-9]+: )\[ *[0-9.]+\] /\1/'
  done_ok "$LOG" "VBUF DONE" "pass=8 fail=0" || BAD=1
done
[ -n "$MADE" ] && rm -rf "${OUT:?}"
exit $BAD
