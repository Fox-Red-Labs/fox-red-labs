#!/bin/bash
# isotp-c on the LP-MSPM33C321A as a RAM image. BUILD ONLY: never touches a probe or a board.
#   bash build.sh              -> out/isotp.out, isotp.map, build.log, size.txt       Env: OPT (default -Os), SYSCONFIG_DIR
#   STOCK=1 bash build.sh      -> out-stock/: the library without block-size-0.patch
#   CONTROL=1 bash build.sh    -> out-control/: the library's big-endian frame layout forced (the control run)
# The library is third-party/isotp-c (not edited; the patch goes onto the copy in out/src) and the checks are ports/isotp-c-c2000/board/main.c; the board name and the cycles in a microsecond are set below.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; LC="$REPO/third-party/isotp-c"; C2="$REPO/ports/isotp-c-c2000/board"
B="$HERE/out"; ORDER=(); [ "${STOCK:-0}" = 1 ] && B="$HERE/out-stock"; [ "${CONTROL:-0}" = 1 ] && { B="$HERE/out-control"; ORDER=(-Wno-builtin-macro-redefined -D__BYTE_ORDER__=__ORDER_BIG_ENDIAN__); }
. "$REPO/ports/libcanard-mspm33/board/build_ram.sh"
mkdir -p "$B/src"; cp "$LC"/isotp.c "$LC"/isotp.h "$LC"/isotp_defines.h "$LC"/isotp_user.h "$C2/isotp_config.h" "$C2/hw.h" "$B/src/"
# the library's file has CR LF line ends, which patch(1) refuses: the copy gets LF
perl -pi -e 's/\r$//' "$B/src/isotp.c"
[ "${STOCK:-0}" = 1 ] || patch -s "$B/src/isotp.c" "$HERE/block-size-0.patch" || { echo "patch failed"; exit 1; }
sed -e 's/LAUNCHXL-F2800137, DCAN/LP-MSPM33C321A, CANFD0/' -e 's/^#define CYC_PER_US 120UL/#define CYC_PER_US 32UL/' "$C2/main.c" > "$B/src/main.c"
for f in "$B/src/main.c" "$B/src/isotp.c" "$HERE/board/hw.c"; do cc1 "${OPT:--Os}" "${COMMON[@]}" ${ORDER[@]+"${ORDER[@]}"} -I"$B/src" -c "$f" -o "$B/o/$(basename "${f%.c}").o"; done
link_ram isotp
