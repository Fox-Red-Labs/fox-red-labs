#!/bin/bash
# build.sh <test path under zephyr/> <outname> [extra cmake args]
# Builds one upstream Zephyr test for lp_am243/am2434/r5f0_0 from a Zephyr checkout (ZEPHYR_BASE, default the main worktree
# at /Volumes/Seagate/frl-ports/zr-main). overlays/<outname>.overlay and overlays/<outname>.conf are picked up automatically.
ZW=${ZW:-/Volumes/Seagate/frl-ports/zephyr-drivers}
. $ZW/.venv/bin/activate
export ZEPHYR_BASE=${ZEPHYR_BASE:-/Volumes/Seagate/frl-ports/zr-main} ZEPHYR_TOOLCHAIN_VARIANT=cross-compile
export CROSS_COMPILE=/Volumes/Seagate/zephyr-ti-night/tc/arm-zephyr-eabi/bin/arm-zephyr-eabi-
export PATH=/opt/ST/STM32CubeCLT_1.22.0/Ninja/bin:$PATH
HERE=$(cd "$(dirname "$0")" && pwd)
S=$1; O=$2; shift 2
OUT=${OUT:-/Volumes/Seagate/frl-ports/am243-out-main}; mkdir -p "${OUT:?}"
EXTRA=""
[ -f $HERE/overlays/$O.overlay ] && EXTRA="$EXTRA -DEXTRA_DTC_OVERLAY_FILE=$HERE/overlays/$O.overlay"
[ -f $HERE/overlays/$O.conf ] && EXTRA="$EXTRA -DEXTRA_CONF_FILE=$HERE/overlays/$O.conf"
cd $ZEPHYR_BASE
rm -rf "${OUT:?}"/"${O:?}"
(cmake -GNinja -DBOARD=lp_am243/am2434/r5f0_0 -DZEPHYR_MODULES=/Volumes/Seagate/frl-ports/am243-modules/cmsis -DPython3_EXECUTABLE=$ZW/.venv/bin/python -S $ZEPHYR_BASE/$S -B $OUT/$O $EXTRA "$@" && ninja -C $OUT/$O) > $OUT/$O.log 2>&1 \
  && { echo "BUILD OK $O"; tail -12 $OUT/$O.log | grep -E "RAM:"; } || { echo "BUILD FAIL $O"; grep -E "error|Error|undefined" $OUT/$O.log | head -6; }
