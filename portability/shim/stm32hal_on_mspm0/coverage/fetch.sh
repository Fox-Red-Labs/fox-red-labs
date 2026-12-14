#!/bin/bash
# Fetches the corpus listed in CORPUS.md into the folder given as the first argument (check free space first: about 1 GB).
# The pinned commits in CORPUS.md are the ones the baseline used; a plain shallow clone takes the latest, so numbers can drift.
# Stops with a non-zero exit when any clone or sparse checkout fails (a half-fetched corpus gives wrong coverage numbers).
set -euo pipefail
mkdir -p "${1:?corpus folder}/libs"; DEST="$(cd "$1" && pwd)"; cd "$DEST"   # canonical before any cd: a relative folder would otherwise be read again from inside libs/
clone() {  # url dir [extra git clone args]; an existing folder counts only when it is a git checkout
  local url="$1" dir="$2"; shift 2
  if [ -d "$dir" ]; then git -C "$dir" rev-parse --git-dir > /dev/null 2>&1 || { echo "FETCH FAILED: $dir exists but is not a git checkout (remove it and rerun)" >&2; exit 1; }; return 0; fi
  git clone --depth 1 "$@" "$url" "$dir" > "clone-$(basename "$dir").log" 2>&1 || { echo "FETCH FAILED: $url (see $DEST/clone-$(basename "$dir").log)" >&2; rm -rf "$dir"; exit 1; }
}
for r in STMicroelectronics/STM32CubeG0 STMicroelectronics/STM32CubeF4; do
  n=${r#*/}
  clone "https://github.com/$r.git" "$n" --filter=blob:none --sparse
done
git -C STM32CubeG0 sparse-checkout set Projects/NUCLEO-G071RB > sparse-g0.log 2>&1 || { echo "FETCH FAILED: sparse checkout of STM32CubeG0 (see $DEST/sparse-g0.log)" >&2; exit 1; }
git -C STM32CubeF4 sparse-checkout set Projects/STM32F411RE-Nucleo > sparse-f4.log 2>&1 || { echo "FETCH FAILED: sparse checkout of STM32CubeF4 (see $DEST/sparse-f4.log)" >&2; exit 1; }
cd libs
for r in afiskon/stm32-ssd1306 4ilo/ssd1306-stm32HAL afiskon/stm32-st7735 afiskon/stm32-ili9341 afiskon/stm32-sdcard afiskon/stm32-i2c-lcd-1602 leech001/MPU6050 ciastkolog/BMP280_STM32 eziya/STM32_HAL_BME280 MaJerle/stm32-ws2811-ws2812-ws2812b-ws281x-tim-pwm-dma-timer Crazy-Geeks/STM32-ARGB-DMA nimaltd/ws28xx mokhwasomssi/stm32_hal_nrf24l01p HardwareLevel/stm32_hal_nrf24_library alejoseb/Modbus-STM32-HAL-FreeRTOS nimaltd/atc eziya/STM32_SPI_MCP2515 nimaltd/HX711 quen0n/DHT11-DHT22-STM32-HAL lbthomsen/stm32-w25qxx MaJerle/stm32-usart-uart-dma-rx-tx nimaltd/spif; do
  clone "https://github.com/$r.git" "$(echo "$r" | tr / _)"
done
echo "fetched libs"
# ST's driver headers, for gen_names.py, gen_types.py and gen_ll.py (names, field lists and signatures only are read from them)
mkdir -p "$DEST/names"; cd "$DEST/names"
for r in stm32f4xx_hal_driver stm32g0xx_hal_driver stm32f1xx_hal_driver stm32l4xx_hal_driver stm32f0xx_hal_driver stm32g4xx_hal_driver cmsis_device_f4 cmsis_device_g0 cmsis_device_f1 cmsis_device_l4 cmsis_device_f0 \
         stm32h7xx_hal_driver stm32h5xx_hal_driver stm32u5xx_hal_driver stm32l1xx_hal_driver stm32wbxx_hal_driver cmsis_device_h7 cmsis_device_h5 cmsis_device_u5 cmsis_device_l1 cmsis_device_wb; do
  clone "https://github.com/STMicroelectronics/$r.git" "$r"
done
echo fetched
