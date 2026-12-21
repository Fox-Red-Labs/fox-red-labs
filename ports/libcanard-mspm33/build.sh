#!/bin/bash
# libcanard v5 checks on the LP-MSPM33C321A as a RAM image. BUILD ONLY: never touches a probe or a board.
#   bash build.sh      -> out/canard.out, canard.map, build.log, size.txt       Env: OPT (default -Os), OUTDIR, SYSCONFIG_DIR
# The library is third-party/libcanard, the checks and the board file are ports/libcanard-am13/board, none edited (the banner line names this board).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; LC="$REPO/third-party/libcanard"; AM="$REPO/ports/libcanard-am13/board"
B="${OUTDIR:-$HERE/out}"; . "$HERE/board/build_ram.sh"
sed 's/libcanard on LP-AM13E230, MCAN0/libcanard on LP-MSPM33C321A, CANFD0/' "$AM/main.c" > "$G/main.c"
INC=(-I"$HERE/board" -I"$AM" -I"$LC/libcanard" -I"$LC/lib/cavl2" -DCANARD_IFACE_COUNT=1 '-DCANARD_CONFIG_HEADER="canard_config.h"')
for f in "$G/main.c" "$AM/test_core.c" "$LC/libcanard/canard.c"; do cc1 "${OPT:--Os}" "${COMMON[@]}" "${INC[@]}" -c "$f" -o "$B/o/$(basename "${f%.c}").o"; done
link_ram canard
