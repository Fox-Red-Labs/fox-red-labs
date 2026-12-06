#!/bin/bash
# Build the engine for the Mac (same sources, defines and glue as the board image) and run tests/*.js against tests/*.expected.
#   ports/jerryscript/host/run_host.sh            -> builds out/jerryscript/host-<profile>/jshost, runs every test, prints PASS/FAIL per test
#   ports/jerryscript/host/run_host.sh file.js    -> runs one file and prints its output
# Env: PROFILE (es.next, lean, minimal), HEAP_KB.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; STACK_LIMIT_KB="${STACK_LIMIT_KB:-128}"   # host frames are 64-bit: the engine stack limit is larger than the board's
. "$HERE/../flags.sh"
OUT="$REPO/out/jerryscript/host-$PROFILE"; mkdir -p "$OUT"
if [ ! -x "$OUT/jshost" ] || [ "$PORT/engine.c" -nt "$OUT/jshost" ] || [ "$HERE/host_main.c" -nt "$OUT/jshost" ]; then
  # -Os like the board; -w hides upstream warnings. A pthread-free single binary.
  clang -Os -w -std=gnu99 "${JFLAGS[@]}" "${JINC[@]}" -I"$PORT" $JSRC "$PORT/engine.c" "$HERE/host_main.c" -lm -o "$OUT/jshost" 2>&1 | grep -m5 error; [ -x "$OUT/jshost" ] || { echo "HOST BUILD FAILED"; exit 1; }
fi
[ $# -ge 1 ] && { "$OUT/jshost" "$1"; exit $?; }
pass=0; fail=0
for t in "$PORT"/tests/*.js; do
  n=$(basename "$t" .js)
  "$OUT/jshost" "$t" | tr -d '\r' > "$OUT/$n.out"
  if cmp -s "$OUT/$n.out" "$PORT/tests/$n.expected"; then echo "PASS $n"; pass=$((pass+1)); else echo "FAIL $n"; diff "$PORT/tests/$n.expected" "$OUT/$n.out" | head -8; fail=$((fail+1)); fi
done
echo "host $PROFILE: $pass passed, $fail failed"
[ $fail = 0 ]
