#!/bin/bash
# m33-tw.sh <tests dir rel to zephyr> <out name> [extra twister args]   (hardware, LP-MSPM33C321A; set the probe serial in hwmap-m33.yaml)
ZW="${ZW:?set ZW to your Zephyr workspace}"; TC="${TC:?set TC to the folder that holds arm-zephyr-eabi}"
. $ZW/.venv/bin/activate
export ZEPHYR_BASE=$ZW/zfull ZEPHYR_TOOLCHAIN_VARIANT=cross-compile CROSS_COMPILE="$TC/arm-zephyr-eabi/bin/arm-zephyr-eabi-"
[ -n "${NINJA_DIR:-}" ] && export PATH="$NINJA_DIR:$PATH"   # set NINJA_DIR if ninja is not already on PATH
export ZEPHYR_EXTRA_MODULES="$ZW/modules/lib/picolibc;$ZW/modules/hal/cmsis_6;$ZW/modules/hal/ti"
R="$(cd "$(dirname "$0")" && pwd)"
T=$1; O=$2; shift 2
cd $ZW/zfull
python3 scripts/twister -p lp_mspm33c321a/mspm33c321a -T $T --force-platform --device-testing --hardware-map $R/hwmap-m33.yaml --flash-command "$R/frl_flash.sh" -O $ZW/m33-out/tw-$O --inline-logs -j1 "$@" > $ZW/m33-out/tw-$O.txt 2>&1
grep -E "passed|failed|errored|SKIPPED|PASSED|FAILED" $ZW/m33-out/tw-$O.txt | tail -15
