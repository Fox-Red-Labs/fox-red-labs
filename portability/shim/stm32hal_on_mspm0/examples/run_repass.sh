#!/bin/bash
# Re-pass of the examples that print only at start (2026-12-12): three runs each through run.sh (or run_st_mspm33.sh), graded by the checker that owns the name
# plus the start-line gate. Images must already be built (out/<name>/<name>.out). Probe lock taken per run; nothing else is touched.
#   run_repass.sh <board> <run dir under logs/<board>> <entry>...      entry = name:image dir:seconds:baud:parity:noverify:checker:gate
#   board mspm0g3519 mspm0g5187 mspm0l1306 mspm0c1104 mspm33c321a; PROBE and CONSOLE come from the environment
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; B="$1"; D="$2"; shift 2; : "${PROBE:?}" "${CONSOLE:?}"
L="$HERE/logs/$B/$D"; mkdir -p "$L"
LOCK=(python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" --)
for e in "$@"; do
  IFS=: read -r name img secs baud par nov chk gate <<< "$e"
  for n in 1 2 3; do
    log="$L/$name-run$n.log"
    if [ "$B" = mspm33c321a ]; then
      RUN=1 BOARD=$B NOVERIFY="${nov/0/}" "${LOCK[@]}" "$HERE/examples/run_st_mspm33.sh" run "$img" "$secs" "$baud" "$par" "$log" > /dev/null 2> "$L/$name-run$n.err"
    else
      BOARD=$B BAUD="$baud" PARITY="$par" NOVERIFY="${nov/0/}" "${LOCK[@]}" "$HERE/run.sh" "$HERE/out/$img/$img.out" "$log" "$secs" > /dev/null 2> "$L/$name-run$n.err"
    fi
    rc=$?; [ -s "$L/$name-run$n.err" ] || rm -f "$L/$name-run$n.err"
    [ $rc -eq 0 ] || { echo "$name run $n: RUN FAILED rc=$rc"; continue; }
    v1="-"; [ "$chk" != none ] && { python3 "$HERE/examples/$chk" "$log" > "$log.check" 2>&1 && v1=PASS || v1=FAIL; sed -i '' "s#$HERE/##g" "$log.check"; }
    # shellcheck disable=SC2086
    python3 "$HERE/examples/check_start_lines.py" "$log" $gate > "$log.start" 2>&1 && v2=PASS || v2=FAIL
    sed -i '' "s#$HERE/##g" "$log.start"   # the checkers print the path they were given: keep it relative to the layer folder
    echo "$name run $n: checker $v1, start lines $v2  ($(tail -1 "$log.start" | cut -c1-150 | sed "s#^.*/logs/#logs/#"))"
  done
done
