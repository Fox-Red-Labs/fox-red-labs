#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Build-server check for the C28x unit-test port. No probe or board is touched.
#   bash ci.sh host|cgt|all      Env: BREAK=1 (expect a wrong count, to show the gate can fail), OUT (scratch folder)
# host: ports/unity-c2000/build_mac.sh with the host compiler, then the Unity summary lines are compared with the expected ones.
# cgt:  ports/unity-c2000/build.sh with the C2000 compiler (FRL_C2000WARE and FRL_C2000_CGT name the folders), then the link and size line are checked.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; U="$HERE/../unity-c2000"; OUT="${OUT:-$HERE/out}"; mkdir -p "$OUT"; rc=0
STAGE="${1:-all}"
want_check="117 Tests 77 Failures 3 Ignored"; want_traps="53 Tests 0 Failures 0 Ignored"
[ "${BREAK:-}" = 1 ] && want_traps="53 Tests 1 Failures 0 Ignored"
fail() { echo "FAIL: $*"; rc=1; }
if [ "$STAGE" = host ] || [ "$STAGE" = all ]; then
  for s in suite_check suite_traps; do
    ( cd "$U" && SUITE=$s OUT="$OUT" bash build_mac.sh > "$OUT/host-$s.log" 2>&1 ) || fail "host build of $s"
    got=$(grep -E '^[0-9]+ Tests [0-9]+ Failures [0-9]+ Ignored' "$OUT/$s-mac/output.txt" | head -1 | tr -d '\r' | sed 's/ *$//')
    want=$want_check; [ $s = suite_traps ] && want=$want_traps
    [ "$got" = "$want" ] && echo "host $s: $got" || fail "host $s: got '$got', want '$want'"
  done
fi
if [ "$STAGE" = cgt ] || [ "$STAGE" = all ]; then
  for s in suite_check suite_traps; do
    ( cd "$U" && SUITE=$s OUT="$OUT" bash build.sh > "$OUT/cgt-$s.log" 2>&1 ) || fail "cgt build of $s"
    line=$(grep -E "^$s-default flash_words=" "$OUT/cgt-$s.log" | head -1 | tr -d '\r' | sed 's/ *$//')
    [ -f "$OUT/$s-default/unity.out" ] && [ -n "$line" ] && echo "cgt $s: $(echo "$line" | cut -d' ' -f2-5)" || fail "cgt $s: no unity.out or size line"
  done
fi
[ $rc = 0 ] && echo "CI OK ($STAGE)" || echo "CI FAILED ($STAGE)"
exit $rc
