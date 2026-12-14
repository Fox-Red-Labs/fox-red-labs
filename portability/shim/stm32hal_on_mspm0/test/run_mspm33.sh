#!/bin/bash
# Flash one self-test image to the LP-MSPM33C321A and read its RAM log back over the probe (the console pins may be covered by a BoosterPack).
#   run_mspm33.sh <image.out> <log-file> [seconds-limit]      env: PROBE (required), SYMS (default fr_log:6144)
# The image sets fr_done to 0xD0D0D0D0 when its rows are written; the log is the text of fr_log. One flash per run.
set -u
REPO="$(cd "$(dirname "$0")/../../../.." && pwd)"; : "${PROBE:?set PROBE to the probe serial}"
python3 "$REPO/mspm33c321a/tools/run_image.py" "$1" "${3:-40}" ${SYMS:-fr_log:6144} --text fr_log --serial "$PROBE" --until fr_done=0xD0D0D0D0 > "$2" 2>&1
sed -i.bak "s#$REPO#<repo>#g" "$2"; rm -f "$2.bak"; cat "$2"
