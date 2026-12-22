#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, rupolom
# Build the base-case image (FreeRTOS): sub-GHz OpenThread CLI (FTD) + BLE
# peripheral through TI's DMM. Runs in WSL, no sudo.
#
#   bash build.sh [name]      name defaults to base-ftd-1
#
# Writes only to ~/subg-base-build/<name>/ (build tree, generated sub-GHz folder) and
# to <this folder>/out/<name>/ (hex, sizes, sha256). The ot-ti checkout
# (~/ot-ti) is read, not changed: it must already carry the project's patches
# (build-ot-ti.sh in the driver folder applies them) and its SDK libraries must be
# built, both true once any library image has been built.
set -euo pipefail

NAME=${1:-base-ftd-1}
case "$NAME" in ""|*[!A-Za-z0-9_-]*) echo "name must be letters, digits, - or _ (it names build folders that are removed and rebuilt)"; exit 2;; esac
BOARD=LP_EM_CC1354P10_1
HERE=$(cd "$(dirname "$0")/.." && pwd)
# The S1G Thread layer, the driver folder (openthread-core-subg-config.h, ot-ti-subg/:
# radio_subg.c, the patches, the wrapper header). Default: ../subghz, the folder beside
# this one; set SUBG_THREAD_DIR to use another place.
THREAD=${SUBG_THREAD_DIR:-$HERE/../subghz}
THREAD=$(cd "$THREAD" && pwd) || { echo "driver folder not found: $THREAD (set SUBG_THREAD_DIR)"; exit 1; }
OT_TI=${OT_TI:-$HOME/ot-ti}
TC=${GCC_ARMCOMPILER:-$HOME/opt/arm-gnu-toolchain-12.2.rel1-x86_64-arm-none-eabi}
ROOT=$HOME/subg-base-build/$NAME
BUILD=$ROOT/build
GEN=$ROOT/src-gen
OUT=$HERE/out/$NAME

export PATH=$HOME/opt/bin:$TC/bin:$PATH
export GCC_ARMCOMPILER=$TC

grep -q OT_TI_SUBG_DMM "$OT_TI/src/CMakeLists.txt" || { echo "ot-ti is missing the subg DMM patch (run build-ot-ti.sh --subg-dmm from the driver folder once)"; exit 1; }
grep -q EM_CC1354P10_1_LP "$OT_TI/examples/apps/dmm/rcp_ble_controller/cc13xx_cc26xx/ble.cmake" || { echo "ot-ti is missing the subg DMM board patch"; exit 1; }

# A generated copy of the sub-GHz folder (links to every file) whose
# rcp_ble_controller-subg.syscfg is this base case's SysConfig script.
rm -rf "$GEN"; mkdir -p "$GEN/ot-ti-subg"
ln -s "$THREAD/openthread-core-subg-config.h" "$GEN/"
ln -s "$THREAD"/ot-ti-subg/* "$GEN/ot-ti-subg/"
rm "$GEN/ot-ti-subg/rcp_ble_controller-subg.syscfg"
cp "$HERE/base/subg_base.syscfg" "$GEN/ot-ti-subg/rcp_ble_controller-subg.syscfg"
# Test only: SUBG_BASE_PHY=2gfsk50kbps154g builds with another of TI's 802.15.4g settings
# (radio_subg.c timing is for 500 kbps; such an image is for BLE sharing checks).
[ -n "${SUBG_BASE_PHY:-}" ] && sed -i "s/2gfsk500kbps154g/$SUBG_BASE_PHY/g" "$GEN/ot-ti-subg/rcp_ble_controller-subg.syscfg"

# TI's RF driver source with the workaround patch, linked in place of the copy in
# TI's prebuilt archive. The patch is written against the file with the sha256
# below (SimpleLink SDK tag lpf2-7.40.00.77, also byte-identical in SDK 8.33).
# SUBG_BASE_NO_RF_PATCH=1 builds without it (reproduces the stalled advert).
RF_SRC=$OT_TI/third_party/ti_simplelink_sdk/repo_cc13xx_cc26xx/source/ti/drivers/rf/RFCC26X2_multiMode.c
RF_SHA=c47a0fbc1cc4b3eafa3fec6f5eb7afd9b9664d322bd1c8be99952e805d8e22f9
PATCH=$HERE/base/patches/rf-driver-power-cycle-on-client-change.patch
RF_ARG=""
if [ "${SUBG_BASE_NO_RF_PATCH:-0}" != 1 ]; then
  [ "$(sha256sum "$RF_SRC" | cut -c1-64)" = "$RF_SHA" ] || { echo "TI's RFCC26X2_multiMode.c is not the version the patch was written for"; exit 1; }
  mkdir -p "$ROOT/rf"; cp "$RF_SRC" "$ROOT/rf/RFCC26X2_multiMode.c"
  [ -f "$PATCH" ] || { echo "RF driver patch not found: $PATCH"; exit 1; }
  patch -s "$ROOT/rf/RFCC26X2_multiMode.c" "$PATCH"
  RF_ARG="-DSUBG_BASE_RF_DRIVER_SRC=$ROOT/rf/RFCC26X2_multiMode.c"
fi

mkdir -p "$BUILD"
cmake -GNinja -S "$OT_TI" -B "$BUILD" \
  -DCMAKE_TOOLCHAIN_FILE="$OT_TI/src/arm-none-eabi-m33.cmake" \
  -DOT_PLATFORM=external \
  -DTI_SIMPLELINK_BOARD=$BOARD \
  -DOT_APP_RCP_BLE_CONTROLLER=1 \
  -DOT_APP_RCP=OFF \
  -DOT_TI_SUBG_DIR="$GEN/ot-ti-subg" \
  -DOPENTHREAD_PROJECT_CORE_CONFIG_FILE=openthread-core-subg-wrapper.h \
  -DSUBG_BASE_DIR="$HERE" \
  "-DCMAKE_PROJECT_ot-cc13x2-cc26x2_INCLUDE=$HERE/base/base-hook.cmake" \
  -DSUBG_BASE_BLE_STACK_FIRST=ON $RF_ARG \
  ${SUBG_BASE_CMAKE_ARGS:-}

cmake --build "$BUILD" --target subg-base-ftd ${SUBG_BASE_BUILD_ARGS:-}

cd "$BUILD/bin"
mkdir -p "$OUT"
arm-none-eabi-size subg-base-ftd.out | tee "$OUT/size.txt"
# -R .nvs: keep stored settings across a reflash, as build-ot-ti.sh does.
arm-none-eabi-objcopy -O ihex -R .nvs subg-base-ftd.out "$OUT/subg-base-ftd.hex"
# The same image without the CCFG record (0x50000000): for a board whose CCFG should stay as it is.
arm-none-eabi-objcopy -O ihex -R .nvs -R .ccfg subg-base-ftd.out "$OUT/subg-base-ftd-noccfg.hex"
cp subg-base-ftd.map "$OUT/" 2>/dev/null || true
(cd "$OUT" && sha256sum subg-base-ftd.hex subg-base-ftd-noccfg.hex | tee sha256.txt)
(cd "$OT_TI" && git rev-parse HEAD) > "$OUT/OT-TI-COMMIT.txt"
(cd "$HERE" && git rev-parse HEAD) > "$OUT/REPO-COMMIT.txt" 2>/dev/null || echo "not a git checkout" > "$OUT/REPO-COMMIT.txt"
echo "$BOARD" > "$OUT/BOARD.txt"
echo "Hex in $OUT"
