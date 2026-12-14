#!/bin/bash
# Builds ST's own example programs, unchanged, for the LP-MSPM33C321A and (optionally) runs one with the console captured. Never writes a board unless RUN is set.
#   run_st_mspm33.sh build <corpus folder> <name> <G0|F4> <example path under Examples> <defines...>
#   RUN=1 PROBE=<serial> CONSOLE=<port> run_st_mspm33.sh run <name> <seconds> <baud> <parity N|O|E> <logfile>
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; . "$HERE/runlib.sh"; export BOARD=mspm33c321a; OUTROOT="${OUT:-$HERE/out}"
case "${1:?build or run}" in
build)
  C="$2"; n="$3"; fam="$4"; ex="$5"; shift 5
  if [ "$fam" = G0 ]; then d="$C/STM32CubeG0/Projects/NUCLEO-G071RB/Examples/$ex"; defs=(-DSTM32G071xx); else d="$C/STM32CubeF4/Projects/STM32F411RE-Nucleo/Examples/$ex"; defs=(-DSTM32F411xE); fi
  src=(); for f in "$d"/Src/*.c; do case "$f" in */system_*.c) ;; *) src+=("$f");; esac; done
  OUT="$OUTROOT" build_or_die "$n" "$HERE/boards/mspm33c321a/selftest.syscfg" "${src[@]}" "-I$d/Inc" "${defs[@]}" -DUSE_HAL_DRIVER -DFR_TRACE_BSP "$@";;
run)
  : "${RUN:?set RUN=1 to write the board}"; : "${PROBE:?}"; : "${CONSOLE:?}"; n="$2"; secs="$3"; baud="$4"; par="$5"; log="$6"
  img="$OUTROOT/$n/$n.out"; SCRUB() { sed -E "s#$HERE#<layer>#g; s#~/]+/#~/#g"; }
  rm -f "$log" "$log.flash"
  PROOF="$(python3 "$HERE/image_proof.py" check "$img" 2>&1)" || { echo "$PROOF" >&2; echo "$PROOF" | SCRUB > "$log.flash"; exit 2; }   # flash only an image its own build stamped
  python3 "$HERE/capture.py" "$CONSOLE" "$baud" "$log" "$par" & CAP=$!; trap 'kill $CAP 2>/dev/null || true' EXIT; sleep 1
  echo "$PROOF" | SCRUB > "$log.flash"
  VER=-v; [ "${NOVERIFY:-}" ] && VER=
  echo "# flash tool started" >> "$log"
  set +e; "${DSLITE:-/Applications/ti/uniflash_9.6.0/deskdb/content/TICloudAgent/osx/ccs_base/DebugServer/bin/DSLite}" flash -c "$HERE/../../../mspm33c321a/MSPM33C321A_$PROBE.ccxml" -e -f $VER "$img" 2>&1 | LC_ALL=C awk -v L="$log" '{print; fflush()} !d && /^Loading Program:/{d=1; print "# flash tool programming (DSLite has the core halted and is loading)" >> L; close(L)}' | SCRUB >> "$log.flash"; RC=${PIPESTATUS[0]}; set -e   # the exit status is DSLite's, not the scrub's
  if [ "$RC" -eq 0 ] && grep -qE '^(fatal|Failed):' "$log.flash"; then RC=1; fi
  if [ "$RC" -eq 0 ]; then python3 "$HERE/image_proof.py" loads "$img" "$log.flash" >> "$log.flash" 2>&1 || RC=2; fi
  if [ "$RC" -ne 0 ]; then echo "flash FAILED (status $RC), see $log.flash" >&2; tail -3 "$log.flash" >&2; kill $CAP 2>/dev/null; wait $CAP 2>/dev/null || true; exit 3; fi
  echo "# flash tool returned. The capture opens before the flash, so the first lines are the image that was on the board before; the new program may already have started above this line (it resets during the verify, and this marker is written by the shell, so a line the new program printed in the same moment can sit just before or after it)" >> "$log"
  sleep "$secs"; kill $CAP 2>/dev/null; wait $CAP 2>/dev/null || true;;
*) echo "run_st_mspm33.sh: unknown mode '$1' (build or run)" >&2; exit 2;;
esac
