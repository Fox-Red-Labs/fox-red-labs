#!/bin/bash
# Compile stm32_clk_hw.inc for each MSPM0 device it covers (build only). Usage: test/clk_hw_check.sh [outdir]
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../../.." && pwd)"
. "$REPO/tools/frl/toolpaths.sh"
OUT="${1:-${TMPDIR:-/tmp}/clk_hw_check}"; mkdir -p "$OUT"
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
for dev in MSPM0G3507 MSPM0G3519 MSPM0G5187 MSPM0L1306 MSPM0L2228 MSPM0C1104; do
  "$CC/bin/tiarmclang" -O2 $ARCH -D__${dev}__ -Wall -I"$SDK/source" -I"$SDK/source/third_party/CMSIS/Core/Include" -c "$HERE/clk_hw_check.c" -o "$OUT/$dev.o" 2> "$OUT/$dev.log" \
    && echo "$dev: builds, $("$CC/bin/tiarmsize" "$OUT/$dev.o" | tail -1 | awk '{print $1" bytes text"}'), $(grep -c warning "$OUT/$dev.log") warnings" \
    || { echo "$dev: FAILED"; grep -m5 error "$OUT/$dev.log"; }
done
# the MSPM33C321A against the MSPM33 SDK headers (Cortex-M33)
SDK33="$(python3 "$REPO/tools/frl/toolpath.py" mspm33_sdk --path)"
"$CC/bin/tiarmclang" -O2 -mcpu=cortex-m33 -mfloat-abi=soft -mthumb -D__MSPM33C321A__ -Wall -I"$SDK33/source" -I"$SDK33/source/third_party/CMSIS/Core/Include" -c "$HERE/clk_hw_check.c" -o "$OUT/MSPM33C321A.o" 2> "$OUT/MSPM33C321A.log" \
  && echo "MSPM33C321A: builds, $("$CC/bin/tiarmsize" "$OUT/MSPM33C321A.o" | tail -1 | awk '{print $1" bytes text"}'), $(grep -c warning "$OUT/MSPM33C321A.log") warnings" \
  || { echo "MSPM33C321A: FAILED"; grep -m8 error "$OUT/MSPM33C321A.log"; }
