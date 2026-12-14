#!/bin/bash
# The UNICOMM route check on the LP-MSPM0G5187: converts test/unicomm_routes.ioc into a pin map for the board, builds test/unicomm_routes_check.c against it
# (with the SPI block's internal loopback), then flashes and captures it <runs> times (default 3) under the probe lock. Nothing is wired: each block uses its own
# loopback (UART loopback bit, SPI internal loopback) or the open I2C bus (no answer, 9 clock edges counted on the SCL pad).
# Prints the "UCR" lines of each run; exit status 0 when every run's first round ended "UCR DONE pass=7 fail=0", 1 when a check failed, 2 when the build, flash or capture failed.
# Back the board up first (frl backup).   run_unicomm_routes.sh [runs] [log-folder]     (PROBE and CONSOLE from the environment, or looked up)
# Expectation: port/EXPECTATION-g5187-routes-2026-12-11.txt
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; . "$HERE/runlib.sh"
export BOARD=mspm0g5187; RUNS="${1:-3}"; case "$RUNS" in ''|*[!0-9]*|0) echo "run_unicomm_routes.sh: runs must be a number, 1 or more (this runner takes no board name: it is the LP-MSPM0G5187 only)" >&2; exit 2;; esac; . "$HERE/examples/kick_env.sh" "$BOARD" || exit 2
LOGD="${2:-$HERE/logs/$BOARD}"; mkdir -p "$LOGD"
[ -n "${FRL_LOCK_HELD:-}" ] || exec python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" -- "$0" "$@"
MADE=""; [ -n "${OUT:-}" ] || { OUT="$(mktemp -d "${TMPDIR:-/tmp}/fr-ucroutes.XXXXXX")"; MADE=1; }; export OUT
PM="$OUT/unicomm_routes_pinmap"; mkdir -p "$PM"
python3 - "$HERE" "$BOARD" "$PM" <<'PY' || exit 2
import sys, os
here, board, out = sys.argv[1:4]
sys.path.insert(0, os.path.join(here, "cubemx"))
import ioc2ti
res, *_ = ioc2ti.convert(os.path.join(here, "test", "unicomm_routes.ioc"), board, out, "unicomm_routes", vcp="USART1")
print(f"pin map: {res['status']}, {len(res['mapped'])} mapped, {len(res['unmapped'])} not mapped, {len(res['routes'])} routes: " + ", ".join(f"{r['st']} on {r['block']}" for r in res["routes"]))
PY
build_or_die unicomm_routes_check "$SYSCFG" "$HERE/test/unicomm_routes_check.c" -DUSE_HAL_DRIVER -DFR_ST_PINMAP -DFR_SPI_INTERNAL_LOOPBACK "-I$PM" >&2 || exit 2
cp "$PM/st_pinmap.h" "$LOGD/unicomm_routes-st_pinmap.h"
BAD=0
for i in $(seq 1 "$RUNS"); do
  LOG="$LOGD/unicomm_routes-run$i.log"
  "$HERE/run.sh" "$OUT/unicomm_routes_check/unicomm_routes_check.out" "$LOG" 12 > /dev/null 2>&1 || { echo "RUN FAILED: see $LOG.flash" >&2; exit 2; }
  after_flash "$LOG" | LC_ALL=C awk '/UCR C1 /{go=1} go&&/UCR/{print "run '"$i"': " $0} /UCR DONE/{if(go)exit}' | sed -E 's/^(run [0-9]+: )\[ *[0-9.]+\] /\1/'
  done_ok "$LOG" "UCR DONE" "pass=7 fail=0" || BAD=1
done
[ -n "$MADE" ] && rm -rf "${OUT:?}"
exit $BAD
