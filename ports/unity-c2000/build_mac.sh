#!/bin/bash
# The same suite on the Mac, with the 32-bit Unity widths forced (host/mac/unity_config.h). Never touches a board.
#   [SUITE=suite_check] [OUT=<folder>] bash build_mac.sh  -> $OUT/<suite>-mac/unity-mac and its output in $OUT/<suite>-mac/output.txt
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
SUITE="${SUITE:-suite_check}"; OUT="${OUT:-$HERE/out}"; W="$OUT/$SUITE-mac"; rm -rf "$W"; mkdir -p "$W/unity"
cp "$REPO/third-party/unity/src/"*.[ch] "$W/unity/"
if [ -n "${PATCH:-}" ]; then ( cd "$W/unity" && patch -s -p1 < "$HERE/patches/unity-c28x.patch" ); fi
( cd "$HERE/tests" && python3 "$HERE/host/gen_runner.py" "$SUITE.c" "$W/runner.c" --defs="-DUNITY_SUPPORT_64 -DUNITY_INCLUDE_DOUBLE -DUNITY_INCLUDE_PRINT_FORMATTED" ) 2>"$W/runner.log"
cc -std=c11 -O1 -Wall -Wno-format -Wno-format-security -DUNITY_INCLUDE_CONFIG_H -I"$W/unity" -I"$HERE/host/mac" -I"$HERE/board" -I"$HERE/tests" \
   "$W/unity/unity.c" "$HERE/tests/$SUITE.c" "$W/runner.c" "$HERE/board/report.c" "$HERE/host/board_host.c" -lm -o "$W/unity-mac" 2>"$W/build.log"
# no exit-code check: a suite with failing tests exits non-zero on purpose
( cd "$HERE/tests" && "$W/unity-mac" > "$W/output.txt" ) || true
echo "built $W/unity-mac; $(grep -c ':PASS' "$W/output.txt") PASS lines"
