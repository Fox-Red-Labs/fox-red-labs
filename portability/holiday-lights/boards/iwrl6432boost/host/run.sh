#!/bin/bash
# Host test of approach.c with the system C compiler.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${TMPDIR:-/tmp}/approach-host-test.$$
cc -std=c99 -Wall -Wextra -Werror -O1 -I"$HERE/.." -o "$OUT" "$HERE/test_approach.c" "$HERE/../approach.c" -lm
"$OUT"; RC=$?
rm -f "$OUT"
exit $RC
