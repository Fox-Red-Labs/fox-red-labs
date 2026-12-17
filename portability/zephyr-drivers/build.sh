#!/bin/bash
# Build one stock Zephyr sample for the LP-MSPM0G3519 with this folder's overlay.
#   build.sh <adc|fade_led|nvs|settings|thermometer>
# ZW  Zephyr workspace (see README "Set up and build"); TC  folder holding arm-zephyr-eabi; VENV  venv with west.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; O="$HERE/overlays"
ZW="${ZW:?set ZW to the Zephyr workspace}"; TC="${TC:?set TC to the toolchain folder}"; VENV="${VENV:-$ZW/.venv}"
. "$VENV/bin/activate"
export ZEPHYR_BASE="$ZW/zephyr" ZEPHYR_TOOLCHAIN_VARIANT=cross-compile CROSS_COMPILE="$TC/arm-zephyr-eabi/bin/arm-zephyr-eabi-"
case "$1" in
  adc)         S=samples/drivers/adc/adc_dt;  X="-DEXTRA_DTC_OVERLAY_FILE=$O/g3519_adc_dt.overlay";;
  fade_led)    S=samples/basic/fade_led;      X="-DEXTRA_DTC_OVERLAY_FILE=$O/g3519_fade_led.overlay";;
  nvs)         S=samples/subsys/kvss/nvs;     X="-DEXTRA_DTC_OVERLAY_FILE=$O/g3519_nvs.overlay";;
  settings)    S=samples/subsys/settings;     X="-DEXTRA_DTC_OVERLAY_FILE=$O/g3519_nvs.overlay -DEXTRA_CONF_FILE=$O/g3519_board.conf";;
  thermometer) S=samples/sensor/thermometer;  X="-DEXTRA_DTC_OVERLAY_FILE=$O/g3519_thermometer.overlay -DEXTRA_CONF_FILE=$O/g3519_board.conf";;
  *) echo "usage: build.sh adc|fade_led|nvs|settings|thermometer" >&2; exit 2;;
esac
cd "$ZW/zephyr"
west build -p always -b lp_mspm0g3519 "$S" -d "${OUT:-${TMPDIR:-/tmp}/zephyr-drivers/$1}" -- $X
