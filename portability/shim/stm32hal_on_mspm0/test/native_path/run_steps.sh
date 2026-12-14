#!/bin/bash
# Build, flash and run the steps of the native path on the LP-MSPM0G3507, three runs each, under the probe lock. Back the board up first (frl backup).
#   run_steps.sh <log folder> [steps, default "0 1 2 3 4 5"]     env: PROBE (required), CONSOLE (default /dev/cu.usbmodem<PROBE>1)
#   run_steps.sh --grade <log folder>                            grades the logs already there; needs no board
# Per step: <log>/step<n>-run<k>.log (+ .flash), the size line in <log>/sizes.txt, one verdict line per run in <log>/summary.txt.
# A run passes only when the build and the flash succeeded and the console log has, after the "# flash tool returned" marker run.sh writes, at least one
# complete round (it starts at "NP 01", ends at "NP DONE") and every complete round ends "NP DONE 08 of 08" with no FAIL line. Lines before the marker
# belong to the image that was on the board before. Exit status: 0 when every run passed, 1 otherwise.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; LAYER="$(cd "$HERE/../.." && pwd)"; REPO="$(cd "$LAYER/../../.." && pwd)"

# grade_log <console log>: prints "rounds=<n> bad=<n> <reason>", returns 0 when the log passes.
grade_log() {
  local r
  r=$(LC_ALL=C awk '
    /^# flash tool returned/ { m = 1; inseg = 0; next }
    !m { next }
    !inseg { if ($0 ~ /NP 01 /) { inseg = 1; fail = 0 } else next }
    / FAIL / { fail = 1 }
    /NP DONE/ { rounds++; if ($0 !~ /NP DONE 08 of 08/ || fail) bad++; inseg = 0 }
    END { if (!m) { print "rounds=0 bad=0 no flash marker (the flash did not finish)"; exit 1 }
          if (!rounds) { print "rounds=0 bad=0 no complete round after the flash"; exit 1 }
          if (bad) { print "rounds=" rounds " bad=" bad " FAIL line or short DONE in " bad " round(s)"; exit 1 }
          print "rounds=" rounds " bad=0 all rounds NP DONE 08 of 08, no FAIL" }' "$1" 2>/dev/null) && { echo "$r"; return 0; }
  echo "${r:-rounds=0 bad=0 log unreadable}"; return 1
}

if [ "${1:-}" = "--grade" ]; then
  [ -d "${2:-}" ] || { echo "usage: run_steps.sh --grade <log folder>" >&2; exit 2; }
  BAD=0; N=0
  for f in "$2"/step*-run*.log; do
    [ -f "$f" ] || continue; N=$((N + 1))
    v=$(grade_log "$f") && s=PASS || { s=FAIL; BAD=$((BAD + 1)); }
    echo "$(basename "$f" .log): $s ($v)"
  done
  [ "$N" -gt 0 ] || { echo "no step logs in $2" >&2; exit 2; }
  echo "$N run(s), $BAD failed"; [ "$BAD" -eq 0 ]; exit $?
fi

: "${PROBE:?set PROBE}"; CONSOLE="${CONSOLE:-/dev/cu.usbmodem${PROBE}1}"; export BOARD=mspm0g3507 PROBE CONSOLE
LOG="$(mkdir -p "$1" && cd "$1" && pwd)"; shift; STEPS="${*:-0 1 2 3 4 5}"
[ -n "${FRL_LOCK_HELD:-}" ] || exec python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" -- "$0" "$LOG" $STEPS
export OUT="${OUT:-$LAYER/out}"
FAILED=0
for s in $STEPS; do
  "$HERE/build_step.sh" "$s" > "$LOG/build-step$s.raw" 2>&1; brc=$?; sed -E 's#/Users/[^/]+/#~/#g' "$LOG/build-step$s.raw" > "$LOG/build-step$s.log"; rm -f "$LOG/build-step$s.raw"   # no home folder in a kept log
  [ "$brc" -eq 0 ] || { echo "step $s: BUILD FAILED" | tee -a "$LOG/summary.txt"; FAILED=1; continue; }
  awk -v s="$s" '/^[ \t]+[0-9]+[ \t]+[0-9]+/{print "step " s ": text=" $1 " data=" $2 " bss=" $3}' "$LOG/build-step$s.log" >> "$LOG/sizes.txt"
  for k in 1 2 3; do
    "$LAYER/run.sh" "$OUT/np_step$s/np_step$s.out" "$LOG/step$s-run$k.log" 8 > /dev/null 2>&1; rc=$?
    v=$(grade_log "$LOG/step$s-run$k.log"); g=$?
    [ "$rc" -eq 0 ] && [ "$g" -eq 0 ] && verdict=PASS || { verdict=FAIL; FAILED=1; }
    echo "step $s run $k: $verdict flash rc=$rc, $v" | tee -a "$LOG/summary.txt"
  done
done
exit "$FAILED"
