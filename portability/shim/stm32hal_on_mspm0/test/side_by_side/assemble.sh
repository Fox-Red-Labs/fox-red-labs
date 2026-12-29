#!/bin/bash
# Assembles the side-by-side project for the NUCLEO-G071RB outside this repository.
#   assemble.sh [folder]        or set SBS_DIR (about 70 MB; the script checks free space)
# Fetches, at pinned commits, ST's HAL driver, ST's CMSIS device files and CMSIS core (all public, STMicroelectronics) and the third-party library
# afiskon/stm32-ssd1306 (MIT), then lays them out beside our own files (project/ next to this script) as a CubeMX Makefile project:
#   <folder>/project/    the STM32 project (this is the folder `frl port` and `make` take)
#   <folder>/upstream/   the four clones
#   <folder>/PINS.txt    what was fetched, at which commit
# Only our own files and this script are tracked in the repository; nothing fetched is copied back.
# One edit is made to the fetched library: a one-line getter for its frame buffer is appended to ssd1306.c (the buffer is a file-scope static
# there), so the program can checksum what it sends. Both boards build the same edited file.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
DEST="${1:-${SBS_DIR:-}}"
[ -n "$DEST" ] || { echo "assemble.sh: name a folder outside the repository: assemble.sh <folder>, or set SBS_DIR" >&2; exit 2; }
mkdir -p "$DEST"; DEST="$(cd "$DEST" && pwd)"
FREE_KB=$(df -k "$DEST" | awk 'NR==2 {print $4}')
[ "$FREE_KB" -gt 150000 ] || { echo "assemble.sh: only $((FREE_KB/1024)) MB free in $DEST; need about 150 MB" >&2; exit 1; }

HAL_SHA=289ef6c8ff0922878e99d253f29be76851f8f28e       # STMicroelectronics/stm32g0xx_hal_driver
DEV_SHA=7c77b7cbcee497dfbb5cc08f9562a80515e78013       # STMicroelectronics/cmsis_device_g0
CORE_SHA=b7487de1303e2eb77c402432e368691e9dcfb5f0      # STMicroelectronics/cmsis_core, tag v5.9.0_20250520
SSD_SHA=25bd2e93aa8fe556ea52929fd20f736ca4b1d736       # afiskon/stm32-ssd1306

pin() {  # url dir sha: a shallow checkout of exactly that commit
  local url="$1" dir="$DEST/upstream/$2" sha="$3"
  if [ -d "$dir/.git" ] && [ "$(git -C "$dir" rev-parse HEAD 2>/dev/null)" = "$sha" ]; then return 0; fi
  rm -rf "$dir"; mkdir -p "$dir"
  git -C "$dir" init -q
  git -C "$dir" fetch -q --depth 1 "$url" "$sha" || { echo "FETCH FAILED: $url at $sha" >&2; exit 1; }
  git -C "$dir" checkout -q FETCH_HEAD
  [ "$(git -C "$dir" rev-parse HEAD)" = "$sha" ] || { echo "FETCH FAILED: $dir is not at $sha" >&2; exit 1; }
}
pin https://github.com/STMicroelectronics/stm32g0xx_hal_driver.git stm32g0xx_hal_driver "$HAL_SHA"
pin https://github.com/STMicroelectronics/cmsis_device_g0.git cmsis_device_g0 "$DEV_SHA"
pin https://github.com/STMicroelectronics/cmsis_core.git cmsis_core "$CORE_SHA"
pin https://github.com/afiskon/stm32-ssd1306.git stm32-ssd1306 "$SSD_SHA"

P="$DEST/project"; U="$DEST/upstream"
rm -rf "$P"; mkdir -p "$P"
cp -R "$HERE/project/." "$P/"                                   # our own files: .ioc, Core/, Makefile, linker script

mkdir -p "$P/Drivers/STM32G0xx_HAL_Driver" "$P/Drivers/CMSIS/Device/ST/STM32G0xx" "$P/Middlewares/Third_Party/ssd1306"
cp -R "$U/stm32g0xx_hal_driver/Inc" "$U/stm32g0xx_hal_driver/Src" "$U/stm32g0xx_hal_driver/LICENSE.md" "$P/Drivers/STM32G0xx_HAL_Driver/"
cp -R "$U/cmsis_core/Include" "$P/Drivers/CMSIS/Include"
cp -R "$U/cmsis_device_g0/Include" "$P/Drivers/CMSIS/Device/ST/STM32G0xx/Include"
cp "$U/cmsis_device_g0/Source/Templates/system_stm32g0xx.c" "$P/Core/Src/"
cp "$U/cmsis_device_g0/Source/Templates/gcc/startup_stm32g071xx.s" "$P/"
for f in ssd1306.c ssd1306.h ssd1306_fonts.c ssd1306_fonts.h LICENSE; do cp "$U/stm32-ssd1306/ssd1306/$f" "$P/Middlewares/Third_Party/ssd1306/" 2>/dev/null || cp "$U/stm32-ssd1306/$f" "$P/Middlewares/Third_Party/ssd1306/"; done
printf '\n/* side-by-side proof: read access to the frame buffer, appended by assemble.sh */\nconst uint8_t *ssd1306_GetBuffer(void) { return SSD1306_Buffer; }\n' >> "$P/Middlewares/Third_Party/ssd1306/ssd1306.c"

# The HAL configuration, as CubeMX writes it: ST's template with the modules this program uses (cortex, dma, exti, flash, gpio, i2c, pwr, rcc, uart) on
MODS="ADC CEC COMP CRC CRYP DAC FDCAN I2S IRDA IWDG LPTIM HCD PCD RNG RTC SMARTCARD SMBUS SPI TIM USART WWDG"
EXPR=(); for m in $MODS; do EXPR+=(-e "s|^#define HAL_${m}_MODULE_ENABLED|/*#define HAL_${m}_MODULE_ENABLED   */|"); done
sed "${EXPR[@]}" "$P/Drivers/STM32G0xx_HAL_Driver/Inc/stm32g0xx_hal_conf_template.h" > "$P/Core/Inc/stm32g0xx_hal_conf.h"

{ echo "side-by-side project, assembled by test/side_by_side/assemble.sh"
  echo "stm32g0xx_hal_driver $HAL_SHA"; echo "cmsis_device_g0      $DEV_SHA"; echo "cmsis_core           $CORE_SHA"; echo "afiskon/stm32-ssd1306 $SSD_SHA"; } > "$DEST/PINS.txt"
echo "assembled: $P"
echo "ST build:  make -C $P -j8   (arm-none-eabi-gcc from STM32CubeCLT on PATH or GCC_PATH=<its bin folder>)"
echo "TI port:   python3 tools/frl/frl.py port $P --to mspm0g3507 --out <folder>"
