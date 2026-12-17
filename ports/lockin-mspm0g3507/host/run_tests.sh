#!/bin/sh
# Build and run the lock-in unit test with the host C compiler. Output goes to logs/host-test.txt as well.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; OUT="${TMPDIR:-/tmp}/lockin-host-test.$$"
cc -std=c99 -O2 -Wall -Wextra -D_USE_MATH_DEFINES -o "$OUT" "$HERE/test_lockin.c" "$HERE/../lockin/lockin.c" -lm
"$OUT" | tee "$HERE/../logs/host-test.txt"
rm -f "$OUT"
