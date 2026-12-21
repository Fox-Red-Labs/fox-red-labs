#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, rupolom
# Bench variants of the base case, for reproducing a fault or looking inside.
# The image itself is built by build.sh. Runs in WSL, no sudo.
#   bash diag-build.sh trace    -> base-ftd-trace   RF driver with counters (`subgble trace`), workaround in
#   bash diag-build.sh nohold   -> base-ftd-nohold  Thread task not held: the boot hang
#   bash diag-build.sh nopatch  -> base-ftd-nopatch TI's RF driver unchanged: the stalled advert
# Log in ~/subg-base-build/<name>.log, output in out/<name>/. The driver folder is found
# the way build.sh finds it (../subghz, or $SUBG_THREAD_DIR); ot-ti at $OT_TI or ~/ot-ti.
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
case "${1:-}" in
  nohold)  NAME=base-ftd-nohold;  export SUBG_BASE_CMAKE_ARGS="-DSUBG_BASE_BLE_STACK_FIRST=OFF" ;;
  nopatch) NAME=base-ftd-nopatch; export SUBG_BASE_NO_RF_PATCH=1 ;;
  trace)   NAME=base-ftd-trace
           SRC=${OT_TI:-$HOME/ot-ti}/third_party/ti_simplelink_sdk/repo_cc13xx_cc26xx/source/ti/drivers/rf/RFCC26X2_multiMode.c
           mkdir -p "$HOME/subg-base-build/rf-trace"; DST=$HOME/subg-base-build/rf-trace/RFCC26X2_multiMode_trace.c
           # SUBG_BASE_RF_FIXES: fix names for rf-trace-patch.py (default pwrcycle); rf-trace-patch.py repeats
           # the text of base/patches/*.patch by hand, so compare the two when TI's file changes.
           python3 "$HERE/rf-trace-patch.py" "$SRC" "$DST" ${SUBG_BASE_RF_FIXES-pwrcycle} || exit 1
           export SUBG_BASE_CMAKE_ARGS="-DSUBG_BASE_RF_DRIVER_SRC=$DST" ;;
  *) echo "usage: diag-build.sh trace|nohold|nopatch"; exit 2 ;;
esac
mkdir -p "$HOME/subg-base-build"
bash "$HERE/build.sh" "$NAME" > "$HOME/subg-base-build/$NAME.log" 2>&1
RC=$?
echo "build $NAME exit $RC"
grep -n "error\|Error 1\|undefined reference\|warning: .*subg_" "$HOME/subg-base-build/$NAME.log" | head -40
tail -n 6 "$HOME/subg-base-build/$NAME.log"
exit $RC
