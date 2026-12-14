#!/bin/bash
# The busy-system image on one board, with the narrowing runner. Builds test/system_busy.c, flashes it, runs it with every feature on; when a feature line fails it
# runs again, without a reflash, with each failing feature alone and then with each other feature switched off in turn (at most 8 re-runs), and says which
# combination fails. Exit status 0 when the first run passes, 1 when a feature fails, 2 when the image did not build or run.
#   run_busy.sh <board> [log-folder]       boards: mspm0g3519 mspm0g5187 mspm0l2228 (PROBE and CONSOLE from the environment, or the board's entry in tools/bench/boards.json)
#   env: OUT (build folder); the mask is written through OpenOCD (examples/busy_mask.py) after start-up and before main
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; . "$HERE/runlib.sh"
export BOARD="${1:?board}"; LOGD="${2:-$HERE/logs/$BOARD}"; mkdir -p "$LOGD"; export OUT="${OUT:-$HERE/out}"
. "$HERE/examples/kick_env.sh" "$BOARD" || exit 2
[ -n "${FRL_LOCK_HELD:-}" ] || exec python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" -- "$0" "$@"
NAMES=(uart spi adc pwm timer i2c clock); NFEAT=${#NAMES[@]}; ALL=$(( (1 << NFEAT) - 1 ))
IMG="$OUT/system_busy/system_busy.out"; T0=$(date +%s); FLASHED=""
if [ -z "${KICK_PREBUILT:-}" ]; then build_or_die system_busy "$SYSCFG" "$HERE/test/system_busy.c" -DUSE_HAL_DRIVER -DFR_SPI_INTERNAL_LOOPBACK >&2; fi
[ -f "$IMG" ] || { echo "BUSY FAIL: no image"; exit 2; }
run_mask() {   # <mask> <log>: the first call flashes (all features on); later calls write the mask through the debugger and capture the run
  local mask="$1" log="$2"
  if [ -n "$FLASHED" ]; then
    rm -f "$log"; python3 "$HERE/capture.py" "$CONSOLE" 115200 "$log" N & local cap=$!; sleep 1
    python3 "$HERE/examples/busy_mask.py" "$PROBE" "$IMG" "$mask" 2>&1 | sed -E 's#/Users/[^/]+/#~/#g' > "$log.mask"; local mrc=${PIPESTATUS[0]}
    sleep 9; kill $cap 2>/dev/null; wait $cap 2>/dev/null
    [ "$mrc" -eq 0 ] || { echo "BUSY FAIL: the mask write failed (status $mrc, see $log.mask); a re-run without the mask says nothing"; exit 2; }
  else
    "$HERE/run.sh" "$IMG" "$log" 11 > /dev/null 2>&1 || { echo "BUSY FAIL: flash or run failed (see $log.flash)"; exit 2; }
    FLASHED=1
  fi
}
verdict() {   # <log>: the names of the failing features on one line, OK when none, NORESULT when the COUNT line is missing
  python3 - "$1" "${NAMES[*]}" <<'PY'
import re, sys
log, names = sys.argv[1], sys.argv[2].split()
t = open(log, errors="replace").read()
if "COUNT boot=1 of 1" not in t: print("NORESULT"); sys.exit()
print(" ".join(names[i - 1] for i in range(1, len(names) + 1) if re.search(rf"\bB{i} \S+ FAIL ", t)) or "OK")
PY
}
bit() { local n=0 i; for i in "${!NAMES[@]}"; do [ "${NAMES[$i]}" = "$1" ] && n=$i; done; echo $(( 1 << n )); }
LOG="$LOGD/busy-all.log"; run_mask "$ALL" "$LOG"; V="$(verdict "$LOG")"
echo "busy, all features on: $V ($(( $(date +%s) - T0 )) s including the build)"
grep -aE "(B[0-9] [a-z0-9_.]+ (PASS|FAIL|SKIP)|COUNT boot|^run )" "$LOG" | sed -E 's/^\[ *[0-9.]+\] //' | cut -c1-240
[ "$V" = OK ] && exit 0
[ "$V" = NORESULT ] && { echo "BUSY FAIL: the image printed no result (a hang or a fault); see $LOG"; exit 2; }
RERUNS=0; FAILING=($V); ALONE_FAIL=""; REMOVED_FIX=""; NORES=""
for f in "${FAILING[@]}"; do
  [ $RERUNS -ge 8 ] && break; RERUNS=$((RERUNS+1)); run_mask "$(bit "$f")" "$LOGD/busy-alone-$f.log"; v="$(verdict "$LOGD/busy-alone-$f.log")"
  echo "  $f alone: $v"; [ "$v" = NORESULT ] && NORES="$NORES $f"; case " $v " in *" $f "*) ALONE_FAIL="$ALONE_FAIL $f";; esac
done
for g in "${NAMES[@]}"; do
  [ $RERUNS -ge 8 ] && break; case " ${FAILING[*]} " in *" $g "*) continue;; esac
  RERUNS=$((RERUNS+1)); run_mask $(( ALL & ~$(bit "$g") )) "$LOGD/busy-without-$g.log"; v="$(verdict "$LOGD/busy-without-$g.log")"
  echo "  all but $g: $v"; [ "$v" = OK ] && REMOVED_FIX="$REMOVED_FIX $g"; [ "$v" = NORESULT ] && NORES="$NORES -$g"
done
if [ -n "$ALONE_FAIL" ]; then echo "BUSY FAIL: ${FAILING[*]} fails; alone it fails too:$ALONE_FAIL (a fault of that feature, not of the mix)"
elif [ -n "$REMOVED_FIX" ]; then echo "BUSY FAIL: ${FAILING[*]} fails only in the mix; it passes when this is switched off:$REMOVED_FIX"
elif [ -n "$NORES" ]; then echo "BUSY FAIL: ${FAILING[*]} fails; re-runs printed no result for:$NORES (a hang or a fault, a leading - is the run without that feature), so the cause is not established"
else echo "BUSY FAIL: ${FAILING[*]} fails in the mix and passes alone; no single other feature removes it (two or more together, or the load)"; fi
echo "re-runs used: $RERUNS of 8; logs in $LOGD"
exit 1
