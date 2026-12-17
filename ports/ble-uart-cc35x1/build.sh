#!/bin/bash
# Build the NUS bridge for the LP-EM-CC35X1 on TI's Zephyr repository (tag v4.4.0-ti-01.01.00.02) and make the full flash set
# with the SimpleLink Wi-Fi Toolbox 4.3.23. BUILD ONLY: never touches a probe or a board.
# Variables: WS (west workspace with the Toolbox 4.3.23 toolbox.cmake patch applied),
#   TC (folder holding arm-zephyr-eabi), VENV, OUT (output folder), SDK (Wi-Fi SDK), TB (Toolbox), SDKFLOW (a built SDK drivers/empty folder, for layout files).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
: "${WS:?}" "${TC:?}" "${VENV:?}" "${OUT:?}" "${SDK:?}" "${TB:?}" "${SDKFLOW:?}"
. "$VENV/bin/activate"
export ZEPHYR_TOOLCHAIN_VARIANT=cross-compile CROSS_COMPILE="$TC/arm-zephyr-eabi/bin/arm-zephyr-eabi-" PATH="$TB:$PATH"
FUSE="$TB/programmer/configuration_files/sdk_example_key/fuse_prog_inst_param.CC35XXE.json"
HOSTAP_INC="$WS/modules/hal/ti/simplelink_wff3/third_party/hostap"
export CPATH="$HOSTAP_INC"
cd "$WS"
# The module adds --include=ti_config/build_configs.h to every file (picolibc too) but the include path only to its own libraries; CPATH makes the compiler find it everywhere
west build -p always -b lp_em_cc35x1/cc3551e "$HERE/app" -d "$OUT/nus" -- \
  -DEXTRA_DTC_OVERLAY_FILE="$WS/zephyr/boards/ti/lp_em_cc35x1/lp_em_cc35x1_8m.overlay" -DCONFIG_CC35XXE_FLASH_PROFILE_IS25WJ064F=y -DCONFIG_CC35XXE_FUSE_CONFIG="\"$FUSE\""
B="$OUT/full-nus"; rm -rf "$B"; mkdir -p "$B"; cp "$OUT/nus/zephyr/zephyr.elf" "$B/"
make -s -f "$TB/scripts/makefile" all SDK_DIR="$SDK" SYSCONFIG_ARTIFACT="$SDKFLOW" BUILD_DIR="$B" BUILD_ARTIFACT="$B/zephyr.elf" TOOLBOX_DIR="$TB"
echo "tool_settings: $B/toolbox/tool_settings.json"
