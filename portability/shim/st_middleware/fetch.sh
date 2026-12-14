#!/bin/bash
# Fetches everything the middleware measure reads into the folder given. Nothing here is copied into the repository.
#   fetch.sh <scratch folder>          (about 1.5 GB; check free space first)
# Layout written: <folder>/STM32CubeG0|F4|F7 (Projects/*/Applications only, blobless clones at the commits below),
#   <folder>/mw/<cube>/{FreeRTOS,FatFs,LwIP,USBD} (ST's middleware repositories at the commit each Cube pins),
#   <folder>/upstream/{CMSIS-FreeRTOS,CMSIS_5} (see CORPUS-middleware.md for the pins and licenses).
set -euo pipefail
D="${1:?scratch folder}"; mkdir -p "$D/mw" "$D/upstream"; cd "$D"
clone() { # url dir sha: an existing folder is moved to the pinned commit, and the script stops unless HEAD is that commit afterwards
  [ -d "$2" ] || git clone -q --filter=blob:none --no-checkout "$1" "$2"
  git -C "$2" checkout -q --detach "$3" || { echo "FETCH FAILED: $2 cannot be moved to $3" >&2; exit 1; }
  head=$(git -C "$2" rev-parse HEAD); case "$head" in "$3"*) ;; *) echo "FETCH FAILED: $2 is at $head, not $3" >&2; exit 1;; esac
}
clone https://github.com/STMicroelectronics/STM32CubeG0.git STM32CubeG0 51075a5d
clone https://github.com/STMicroelectronics/STM32CubeF4.git STM32CubeF4 94895b5f
clone https://github.com/STMicroelectronics/STM32CubeF7.git STM32CubeF7 74d649d0
# ST's middleware repositories; each Cube pins its own commit (the gitlink in its Middlewares folder)
for c in STM32CubeG0 STM32CubeF4 STM32CubeF7; do
  for pair in "FreeRTOS stm32-mw-freertos Middlewares/Third_Party/FreeRTOS" "FatFs stm32-mw-fatfs Middlewares/Third_Party/FatFs" \
              "LwIP stm32-mw-lwip Middlewares/Third_Party/LwIP" "USBD stm32-mw-usb-device Middlewares/ST/STM32_USB_Device_Library"; do
    set -- $pair
    sha=$(git -C $c ls-tree HEAD $3 | awk '{print $3}'); [ -n "$sha" ] || continue
    [ -d mw/$2 ] || git clone -q --filter=blob:none --no-checkout https://github.com/STMicroelectronics/$2.git mw/$2
    [ -d mw/$c-$1 ] || git -C mw/$2 worktree add -q --detach "$D/mw/$c-$1" $sha
    # an existing worktree counts only at the commit this Cube pins (a pin change or an interrupted fetch leaves another one)
    [ "$(git -C "mw/$c-$1" rev-parse HEAD)" = "$sha" ] || git -C "mw/$c-$1" checkout -q --detach "$sha"
    [ "$(git -C "mw/$c-$1" rev-parse HEAD)" = "$sha" ] || { echo "FETCH FAILED: mw/$c-$1 is not at $sha" >&2; exit 1; }
  done
done
# upstream pieces the layer reuses
clone https://github.com/ARM-software/CMSIS-FreeRTOS.git upstream/CMSIS-FreeRTOS v11.2.0
clone https://github.com/ARM-software/CMSIS_5.git upstream/CMSIS_5 5.9.0
# the F7 HAL driver, read by stm32hal_on_mspm0/gen_eth.py for the Ethernet type names and signatures
mkdir -p names; [ -d names/stm32f7xx_hal_driver ] || git clone -q --filter=blob:none --no-checkout https://github.com/STMicroelectronics/stm32f7xx_hal_driver.git names/stm32f7xx_hal_driver
git -C names/stm32f7xx_hal_driver checkout -q --detach e87904585ac637409e7697a1992d3ff7a7c13586
[ "$(git -C names/stm32f7xx_hal_driver rev-parse HEAD)" = e87904585ac637409e7697a1992d3ff7a7c13586 ] || { echo "FETCH FAILED: names/stm32f7xx_hal_driver is not at the pin" >&2; exit 1; }
echo fetched
