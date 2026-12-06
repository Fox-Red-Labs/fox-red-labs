#!/bin/bash
# Build every rung of the size ladder for two workloads and write one table.
#   min   one test, one assertion (the framework alone)
#   wide  suite_assert: 91 tests that use every assertion family the rung keeps
# Usage: OUT=<scratch> bash host/ladder.sh > logs/size.txt     (build only; never touches a board)
HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT=${OUT:?set OUT}; mkdir -p $OUT
size_of() {   # name suite rung opt  -> prints "flash static_ram" or the link error
  local name=$1 suite=$2 rung=$3 opt=$4 w=$OUT/$1
  rm -rf $w
  if OUT=$OUT NAME=$name SUITE=$suite RUNG=$rung OPT=$opt bash $HERE/build.sh >$OUT/$name.log 2>&1; then
    local t d b st
    read t d b < <(tail -n +2 $w/size.txt | head -1 | awk '{print $1, $2, $3}')
    st=$(python3 $HERE/host/map_sizes.py $w/unity.map --static)
    echo "$((t + d)) $st"
  else
    # does not fit: link again into a pretend 256 kB flash to learn how big it would be
    if OUT=$OUT NAME=$name-big BIGFLASH=1 SUITE=$suite RUNG=$rung OPT=$opt bash $HERE/build.sh >$OUT/$name-big.log 2>&1; then
      read t d b < <(tail -n +2 $OUT/$name-big/size.txt | head -1 | awk '{print $1, $2, $3}')
      echo "does not fit: $((t + d)) (over by $((t + d - 16384)))  $(python3 $HERE/host/map_sizes.py $OUT/$name-big/unity.map --static)"
    else echo "did not build"; fi
  fi
}
row() { local rung=$1 opt=${2:--Os} r1 r2
  r1=$(size_of min-$rung-${opt#-} min $rung $opt); r2=$(size_of wide-$rung-${opt#-} suite_assert $rung $opt)
  printf "%-18s %-4s | %-26s | %s\n" "$rung" "${opt#-}" "$r1" "$r2"
}
echo "rung               opt  | min: flash, static RAM     | wide (91 tests): flash, static RAM"
for r in default no-float-print no-float double int64 no-setjmp no-details printf exec-time lean lean-no-setjmp; do row $r -Os; done
for o in -O2 -Oz; do row lean $o; done
