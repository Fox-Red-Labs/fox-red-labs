#!/bin/bash
set -euo pipefail
# Build ST's own example, unchanged, for the LP-EM-CC2755P10:  build_st.sh <name> <example folder> <ST defines...>
# All of the example's Src/*.c except ST's clock, start-up and newlib files (and the names in $EXCLUDE), its Inc folder on the include path.
HERE="$(cd "$(dirname "$0")/.." && pwd)"; N="$1"; D="$2"; shift 2
mkdir -p "${OUT:-$HERE/out}"; FILES=(); for f in "$D"/Src/*.c; do b="$(basename "$f")"; case "$b" in system_*|startup_*|syscalls*|sysmem*) continue;; esac; case " ${EXCLUDE:-} " in *" $b "*) continue;; esac; FILES+=("$f"); done      # EXCLUDE: file names to leave out
"$HERE/build.sh" "$N" "$HERE/boards/cc2755p10/st.syscfg" "${FILES[@]}" "-I$D/Inc" "$@" 2>&1 | tee "${OUT:-$HERE/out}/$N.build.txt" | tail -1
