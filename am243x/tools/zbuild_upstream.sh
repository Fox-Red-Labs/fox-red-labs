#!/bin/bash
# zbuild_upstream.sh <sample or test path rel to zephyr> <outname> [west args after --]
# Builds upstream Zephyr (4.5 tree at /Volumes/Seagate/frl-ports/zr-upstream) for lp_am243/am2434/r5f0_0.
ZW=/Volumes/Seagate/frl-ports/zephyr-drivers
. $ZW/.venv/bin/activate
export ZEPHYR_BASE=/Volumes/Seagate/frl-ports/zr-upstream ZEPHYR_TOOLCHAIN_VARIANT=cross-compile CROSS_COMPILE=/Volumes/Seagate/zephyr-ti-night/tc/arm-zephyr-eabi/bin/arm-zephyr-eabi- PATH=/opt/ST/STM32CubeCLT_1.22.0/Ninja/bin:$PATH
S=$1; O=$2; shift 2
OUT=/Volumes/Seagate/frl-ports/am243-out; mkdir -p $OUT
cd $ZEPHYR_BASE
rm -rf $OUT/$O; (cmake -GNinja -DBOARD=lp_am243/am2434/r5f0_0 "-DZEPHYR_MODULES=/Volumes/Seagate/frl-ports/am243-modules/cmsis" -DPython3_EXECUTABLE=$ZW/.venv/bin/python -S $ZEPHYR_BASE/$S -B $OUT/$O "$@" && ninja -C $OUT/$O) > $OUT/$O.log 2>&1 && tail -12 $OUT/$O.log | grep -E "FLASH|RAM|Memory|SRAM" || { echo "BUILD FAIL $O"; grep -E "error|Error|undefined" $OUT/$O.log | head -6; }
