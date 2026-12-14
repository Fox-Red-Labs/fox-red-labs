#!/bin/bash
# Fetches ST's sources for the wireless corpus into the folder given as the first argument (check free space first: about 0.4 GB).
# Pinned commits, the ones the baseline used (see CORPUS-wireless.md). Nothing from ST is copied into the repository.
set -euo pipefail
R=${1:?scratch folder}; mkdir -p "$R/names"; cd "$R"
sparse() {   # name url commit paths...
  local n=$1 u=$2 c=$3; shift 3
  [ -d $n ] || git clone -q --filter=blob:none --sparse "$u" $n
  git -C $n sparse-checkout set --skip-checks "$@" >/dev/null 2>&1
  git -C $n fetch -q --depth 1 origin $c 2>/dev/null || git -C $n fetch -q origin $c
  git -C $n checkout -q $c
}
sparse STM32CubeWB  https://github.com/STMicroelectronics/STM32CubeWB.git  30b9c8a589b231ea648c81d80fd0cf1ab92472b9 Projects/P-NUCLEO-WB55.Nucleo/Applications/BLE Utilities
sparse STM32CubeWBA https://github.com/STMicroelectronics/STM32CubeWBA.git da8c6fe9667bdff57c2adb8bf7a76757846f3cbd Projects/NUCLEO-WBA55CG/Applications/BLE Projects/Common Utilities
# the middleware is a submodule of each Cube package: the commit each package pins
for pair in "wpan-wb 1bd646cc51ef0be3b0cea4ce536811655c1def19" "wpan-wba fbcadc7651628c0999afac2defc420eb270774a1"; do
  set -- $pair
  [ -d $1 ] || git clone -q --filter=blob:none https://github.com/STMicroelectronics/stm32-mw-wpan.git $1
  git -C $1 fetch -q origin $2 2>/dev/null || true
  git -C $1 checkout -q $2
done
cd names
for r in stm32wbxx_hal_driver cmsis_device_wb stm32wbaxx_hal_driver cmsis_device_wba p-nucleo-wb55-nucleo-bsp; do
  [ -d $r ] || git clone -q --depth 1 https://github.com/STMicroelectronics/$r.git $r
done
echo "fetched into $R"
