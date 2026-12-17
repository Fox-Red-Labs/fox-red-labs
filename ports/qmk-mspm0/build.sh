#!/bin/bash
# QMK 0.34.8 on the LP-MSPM0G5187 (Cortex-M0+, 80 MHz, 128 kB flash, 32 kB RAM) with arm-none-eabi-gcc, ChibiOS 21.11.x (QMK's fork) and the MSPM0 SDK's DriverLib.
# BUILD ONLY: never touches a probe or a board.
#   bash build.sh            -> out/qmk_transient.{bin,elf,map}; FRL_EEPROM=wl bash build.sh -> out/qmk_wl.*, out/size.txt
#   bash build.sh onekey     -> the same QMK tag's STM32F072 onekey build, size only (out/onekey-f072-size.txt)
# Env: QMK_DIR (default <scratch>/qmk, a clone of tag 0.34.8 with lib/chibios, lib/chibios-contrib, lib/printf, lib/lufa checked out),
#      QMK_VENV (a venv with the `qmk` CLI), GCC_BIN and MAKE_BIN (folders holding arm-none-eabi-gcc and GNU make), MSPM0_SDK, SCRATCH.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
SCRATCH="${SCRATCH:?set SCRATCH to the folder holding the qmk clone and venv}"
QMK_DIR="${QMK_DIR:-$SCRATCH/qmk}"
QMK_VENV="${QMK_VENV:-$SCRATCH/venv}"
GCC_BIN="${GCC_BIN:?folder with arm-none-eabi-gcc}"
MAKE_BIN="${MAKE_BIN:?folder with GNU make}"
export MSPM0_SDK="${MSPM0_SDK:?set MSPM0_SDK}"
export PATH="$QMK_VENV/bin:$GCC_BIN:$MAKE_BIN:$PATH" QMK_HOME="$QMK_DIR"
mkdir -p "$HERE/out"
VARIANT=transient; [ "${FRL_EEPROM:-}" = wl ] && VARIANT=wl   # FRL_EEPROM=wl: EEPROM in the data flash (build only, see README)
cd "$QMK_DIR"
if [ "${1:-}" = onekey ]; then
  qmk compile -kb handwired/onekey/stm32f0_disco -km default > "$HERE/out/onekey-build.log" 2>&1 || { echo "ONEKEY BUILD FAILED"; tail -20 "$HERE/out/onekey-build.log"; exit 1; }
  arm-none-eabi-size .build/handwired_onekey_stm32f0_disco_default.elf | tee "$HERE/out/onekey-f072-size.txt"; exit 0
fi
# 1. the edits to QMK itself (qmk-edits.patch), applied once
if ! git apply --check -R "$HERE/qmk-edits.patch" >/dev/null 2>&1; then git apply "$HERE/qmk-edits.patch"; fi
# 2. the ChibiOS-Contrib-style overlay (start-up, linker script, HAL port TI/MSPM0), copied into lib/chibios-contrib
cp -R "$HERE/overlay/." lib/chibios-contrib/
# 3. the keyboard folder
rm -rf keyboards/frl/lp_mspm0g5187; mkdir -p keyboards/frl; cp -R "$HERE/keyboard" keyboards/frl/lp_mspm0g5187
rm -f qmk_lp_mspm0g5187.bin
qmk compile -e FRL_EEPROM="${FRL_EEPROM:-}" -kb frl/lp_mspm0g5187 -km default > "$HERE/out/build.log" 2>&1 || { echo "BUILD FAILED (out/build.log)"; grep -E "error|undefined|overflow|ERRORS" "$HERE/out/build.log" | head -30; exit 1; }
cp .build/frl_lp_mspm0g5187_default.elf "$HERE/out/qmk_${VARIANT}.elf"; cp .build/frl_lp_mspm0g5187_default.map "$HERE/out/qmk_${VARIANT}.map" 2>/dev/null || true
cp frl_lp_mspm0g5187_default.bin "$HERE/out/qmk_${VARIANT}.bin"
arm-none-eabi-size "$HERE/out/qmk_${VARIANT}.elf" | tee "$HERE/out/size.txt"
echo "warnings: $(grep -c 'warning:' "$HERE/out/build.log")"
