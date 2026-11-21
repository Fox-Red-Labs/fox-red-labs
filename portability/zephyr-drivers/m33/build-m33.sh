#!/bin/bash
# m33-zb.sh <board> <sample path rel to zephyr> <outname> [west args after --]
ZW=/Volumes/Seagate/frl-ports/zephyr-drivers
. $ZW/.venv/bin/activate
export ZEPHYR_BASE=$ZW/zfull ZEPHYR_TOOLCHAIN_VARIANT=cross-compile CROSS_COMPILE=/Volumes/Seagate/zephyr-ti-night/tc/arm-zephyr-eabi/bin/arm-zephyr-eabi- PATH=/opt/ST/STM32CubeCLT_1.22.0/Ninja/bin:$PATH
export ZEPHYR_EXTRA_MODULES="$ZW/modules/lib/picolibc;$ZW/modules/hal/cmsis_6;$ZW/modules/hal/ti"
B=$1; S=$2; O=$3; shift 3
mkdir -p $ZW/m33-out
cd $ZW/zfull
west build -p always -b $B $S -d $ZW/m33-out/$O -- "$@" > $ZW/m33-out/$O.log 2>&1 && tail -12 $ZW/m33-out/$O.log | grep -E "FLASH|RAM|Memory" || { echo BUILD FAIL; grep -E "error|Error" $ZW/m33-out/$O.log | head -8; }
