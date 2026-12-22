#!/bin/bash
# The same Unity, suite and runner on the Mac, for the line-for-line comparison. Same RUNG options as the chip build;
# unity_config.h forces the chip's 32-bit int, long and pointer widths so values print the same.
#   OUT=<scratch folder> [SUITE=suite_assert] [RUNG=lean] [GEN_ARGS=...] bash build_mac.sh   -> $OUT/<name>-mac/unity_mac
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
UNITY=${UNITY:-$HERE/../../third-party/unity}
OUT=${OUT:?set OUT}; SUITE=${SUITE:-suite_assert}; SUITE_DIR=${SUITE_DIR:-$HERE/tests}; RUNG=${RUNG:-lean}
D=$(bash "$HERE/rungs.sh" "$RUNG")
W=$OUT/${NAME:-$SUITE-$RUNG}-mac; mkdir -p $W; cd $W
( cd $SUITE_DIR && python3 $HERE/host/gen_runner.py $SUITE.c $W/runner.c --defs="$D" $GEN_ARGS ) 2>runner.log
clang -O1 -w -DUNITY_INCLUDE_CONFIG_H $D $EXTRA -I$HERE/board -I$SUITE_DIR -I$UNITY/test/tests -I$UNITY/src -I$UNITY/test/tests \
  -o unity_mac $UNITY/src/unity.c $SUITE_DIR/$SUITE.c runner.c
