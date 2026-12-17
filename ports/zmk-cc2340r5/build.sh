#!/bin/bash
# Build ZMK v0.3.0 for the LP-EM-CC2340R5 on TI's Zephyr fork (v3.7.0-ti-1.00.01_ga).
#   SCRATCH=<folder> TI_WS=<fork workspace> TC=<toolchain bin folder> ./build.sh [extra cmake -D args]
# SCRATCH  working folder with: zmk/ (git clone --depth 1 --branch v0.3.0 https://github.com/zmkfirmware/zmk.git, with
#          zmk-device-is-ready.patch applied), lvgl/ (the fork's pinned lvgl commit, 2b498e6f, only to satisfy Kconfig), and
#          .venv/ (Python 3.12 with west, cmake, ninja, pyelftools, pyyaml, packaging, intelhex, pykwalify, lief and ti-simplelink-crc-tool)
# TI_WS    the fork's west workspace (cc2340r5/zephyr-ti/README.md steps 1 to 4)
# TC       bin folder of Zephyr SDK 0.16.8's arm-zephyr-eabi (GCC 12.2). GCC 14.3 from SDK 1.0.1 cannot link TI's ecc.a
#          (built with GCC 12 LTO bytecode).
set -euo pipefail
: "${SCRATCH:?set SCRATCH}" "${TI_WS:?set TI_WS}" "${TC:?set TC}"
HERE="$(cd "$(dirname "$0")" && pwd)"
BUILD=${BUILD:-$SCRATCH/build}
. "$SCRATCH/.venv/bin/activate"
export ZEPHYR_TOOLCHAIN_VARIANT=cross-compile
export CROSS_COMPILE=$TC/arm-zephyr-eabi-
export ZEPHYR_BASE=$TI_WS/zephyr
cd "$ZEPHYR_BASE"
# The fork's last post-build step calls objcopy at a path that is empty here and fails after the CRC step has already
# patched the ELF; the hex is made below. So a failing west build is expected, a missing zmk.elf is not.
west build -p always -b lp_em_cc2340r5 "$SCRATCH/zmk/app" -d "$BUILD" -- \
  -DZephyr_DIR="$ZEPHYR_BASE/share/zephyr-package/cmake" \
  -DZMK_EXTRA_MODULES="$SCRATCH/lvgl;$HERE/board/kconfig-shim" -DZMK_CONFIG="$HERE/board" \
  -DDTC_OVERLAY_FILE="$HERE/board/lp_em_cc2340r5.overlay;$HERE/board/lp_em_cc2340r5.keymap" \
  -DEXTRA_CONF_FILE="$HERE/board/lp_em_cc2340r5.conf" "$@" || echo "west build ended with an error (expected at the objcopy step); checking for the ELF"
test -f "$BUILD/zephyr/zmk.elf"
mkdir -p "$HERE/out"
"$CROSS_COMPILE"objcopy -O ihex "$BUILD/zephyr/zmk.elf" "$HERE/out/zmk_cc2340r5.hex"
"$CROSS_COMPILE"size "$BUILD/zephyr/zmk.elf"
