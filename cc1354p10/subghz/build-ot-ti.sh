#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, rupolom
#
# Build TI's OpenThread port (ot-ti) for the CC1354P10 LaunchPad development kit.
# Runs in WSL Ubuntu with no sudo. See docs/build-ot-ti.md for one-time setup.
#
# Usage: bash build-ot-ti.sh [--subg | --subg-dmm] [BOARD]
#   BOARD defaults to LP_EM_CC1354P10_6. Any other board gets its own build
#   trees and output folders with a suffix, e.g. LP_EM_CC1354P10_1 ->
#   build-ti-cc1354p10-1-subg/, so images for different boards never mix.
#   default:    ot-ti's 2.4 GHz build             -> build-ti-cc1354p10-2g4/
#   --subg:     sub-GHz radio layer               -> build-ti-cc1354p10-subg/
#   --subg-dmm: sub-GHz Thread RCP + BLE HCI controller under TI's DMM
#                                                 -> build-ti-cc1354p10-subg-dmm/
#               TI's layout: BLE HCI on the XDS110 USB UART, Thread Spinel on
#               BoosterPack header pins 39 (TX) / 40 (RX). SUBG_DMM_SPINEL_ON_USB=1
#               swaps them (Spinel on USB, HCI on the pins), for use
#               without a USB serial cable on the pins; output gets a -usbspinel suffix.
# Every mode applies the five patches in ot-ti-subg/ to the ot-ti checkout if
# they are not there yet, so the 2.4 GHz build is no longer ot-ti's stock one.
set -euo pipefail

MODE=2g4
if [ "${1:-}" = "--subg" ]; then MODE=subg; shift
elif [ "${1:-}" = "--subg-dmm" ]; then MODE=subg-dmm; shift; fi
BOARD=${1:-LP_EM_CC1354P10_6}
OT_TI=${OT_TI:-~/ot-ti}
TC=${GCC_ARMCOMPILER:-~/opt/arm-gnu-toolchain-12.2.rel1-x86_64-arm-none-eabi}
HERE=$(cd "$(dirname "$0")" && pwd)
# Board suffix for output folders and build trees ("" for the default -6 board).
if [ "$BOARD" = LP_EM_CC1354P10_6 ]; then SUF=""; else SUF="-${BOARD##*_}"; SUF=${SUF,,}; fi

export PATH=~/opt/bin:$TC/bin:$PATH
export GCC_ARMCOMPILER=$TC
[ -d ~/ti/sysconfig_1.27.0 ] || { echo "SysConfig 1.27.0 missing in ~/ti; see docs/build-ot-ti.md"; exit 1; }

cd "$OT_TI"
# These two act only when OT_TI_SUBG_DIR is set.
if ! grep -q OT_TI_SUBG_DIR CMakeLists.txt; then
  git apply "$HERE/ot-ti-subg/ot-ti-subg.patch"
fi
if ! grep -q OT_TI_SUBG_DMM src/CMakeLists.txt; then
  git apply "$HERE/ot-ti-subg/ot-ti-subg-dmm.patch"
fi
# DMM on the -1 kit: the ot-ti example sets the -6 BLE define and links
# the controller library bundled for the -6; make both follow the board.
if ! grep -q EM_CC1354P10_1_LP examples/apps/dmm/rcp_ble_controller/cc13xx_cc26xx/ble.cmake; then
  git apply "$HERE/ot-ti-subg/ot-ti-subg-dmm-board.patch"
fi
# 2.4 GHz radio.c, changed in every build that uses it: ot-ti's 2.4 GHz ot-rcp
# gave no reply to a TX power get or set sent while the radio was disabled
# (README, Results; cause not established). A host may set the power first.
if ! grep -q "subg: RF_setTxPower" src/radio.c; then
  git apply "$HERE/ot-ti-subg/ot-ti-2g4-txpower.patch"
fi
# `diag subg` diagnostics (a weak hook added to src/diag.c; does nothing unless a driver defines it).
if ! grep -q platformRadioDiagSubg src/diag.c; then
  git apply "$HERE/ot-ti-subg/ot-ti-subg-diag.patch"
fi

# SUBGZ_FULL_MASK=1: all 25 page-23 channels (nothing left out of the supported mask), via its own config wrapper.
WRAP=openthread-core-subg-wrapper.h
[ "${SUBGZ_FULL_MASK:-0}" = 1 ] && WRAP=openthread-core-subgz-wrapper.h
# SUBG_ENFORCE_CHANNEL_MASK=1: test image whose driver refuses channels outside the
# supported mask. Give it its own SUBG_OUT /
# SUBG_BUILD_DIR. Pointless with the full mask, where no channel is outside it.
if [ "${SUBG_ENFORCE_CHANNEL_MASK:-0}" = 1 ]; then
  [ "${SUBGZ_FULL_MASK:-0}" = 1 ] && { echo "SUBG_ENFORCE_CHANNEL_MASK=1 and SUBGZ_FULL_MASK=1 do not combine"; exit 1; }
  WRAP=openthread-core-subg-enforce-wrapper.h
fi
if [ $MODE = subg ]; then
  # SUBG_BUILD_DIR / SUBG_OUT give a build its own build tree and output folder.
  export OT_CMAKE_BUILD_DIR=${SUBG_BUILD_DIR:-build-subg$SUF}
  OUT=${SUBG_OUT:-$HERE/build-ti-cc1354p10$SUF-subg}
  ./script/build "$BOARD" \
    -DOT_TI_SUBG_DIR="$HERE/ot-ti-subg" \
    -DOPENTHREAD_PROJECT_CORE_CONFIG_FILE=$WRAP
  IMAGES="ot-cli-ftd ot-cli-mtd ot-rcp ot-cli-radio"
elif [ $MODE = subg-dmm ]; then
  # ot-ti builds only ot-rcp-ble-controller when OT_APP_RCP_BLE_CONTROLLER is set.
  SUBG_DIR="$HERE/ot-ti-subg"
  VAR=""
  if [ "${SUBG_DMM_SPINEL_ON_USB:-0}" = 1 ]; then
    VAR="-usbspinel"
    # A generated copy of the sub-GHz folder (links to every file) whose
    # syscfg puts Spinel on the XDS110 UART and BLE HCI on header pins 39/40.
    # The build includes ${OT_TI_SUBG_DIR}/.. for the band config header.
    SRC_ROOT="$OT_TI/build-subg-dmm$SUF$VAR-src"
    SUBG_DIR="$SRC_ROOT/ot-ti-subg"
    rm -rf "$SRC_ROOT"; mkdir -p "$SUBG_DIR"
    ln -s "$HERE/openthread-core-subg-config.h" "$SRC_ROOT/"
    ln -s "$HERE"/ot-ti-subg/* "$SUBG_DIR"/
    rm "$SUBG_DIR/rcp_ble_controller-subg.syscfg"
    sed -e 's|^UART2_BLE.\$hardware *= system.deviceData.board.components.XDS110UART;|UART2_BLE.uart.txPin.$assign = "boosterpack.39";\nUART2_BLE.uart.rxPin.$assign = "boosterpack.40";|' \
        -e 's|^UART2_Thread.uart.txPin.\$assign = "boosterpack.39";|UART2_Thread.$hardware = system.deviceData.board.components.XDS110UART;|' \
        -e '/^UART2_Thread.uart.rxPin.\$assign = "boosterpack.40";/d' \
        "$HERE/ot-ti-subg/rcp_ble_controller-subg.syscfg" > "$SUBG_DIR/rcp_ble_controller-subg.syscfg"
    [ "$(grep -c 'XDS110UART' "$SUBG_DIR/rcp_ble_controller-subg.syscfg")" = 1 ] &&
      grep -q '^UART2_Thread.\$hardware' "$SUBG_DIR/rcp_ble_controller-subg.syscfg" ||
      { echo "UART swap did not apply"; exit 1; }
  fi
  export OT_CMAKE_BUILD_DIR=${SUBG_DMM_BUILD_DIR:-build-subg-dmm$SUF$VAR}
  OUT=${SUBG_DMM_OUT:-$HERE/build-ti-cc1354p10$SUF-subg-dmm$VAR}
  ./script/build "$BOARD" \
    -DOT_APP_RCP_BLE_CONTROLLER=1 \
    -DOT_TI_SUBG_DIR="$SUBG_DIR" \
    -DOPENTHREAD_PROJECT_CORE_CONFIG_FILE=$WRAP
  IMAGES="ot-rcp-ble-controller"
else
  export OT_CMAKE_BUILD_DIR=build$SUF
  OUT=$HERE/build-ti-cc1354p10$SUF-2g4
  ./script/build "$BOARD"
  IMAGES="ot-cli-ftd ot-cli-mtd ot-rcp ot-cli-radio"
fi

cd "$OT_CMAKE_BUILD_DIR/bin"
rm -f ./*.bin   # raw binaries span flash 0x0 to CCFG 0x50000000 (~1.3 GB); flash the .hex or .out
arm-none-eabi-size $(for f in $IMAGES; do echo "$f.out"; done)
mkdir -p "$OUT"
# -R .nvs: TI's NVS region (OpenThread settings, 0xFB800-0x100000 on the
# CC1354P10) is a loadable section, so a hex with it rewrites the settings on
# every flash. Without it a reflash keeps them; erase the region when the stack changes.
for f in $IMAGES; do
  arm-none-eabi-objcopy -O ihex -R .nvs "$f.out" "$OUT/$f.hex"
done
(cd "$OT_TI" && git rev-parse HEAD) > "$OUT/OT-TI-COMMIT.txt"
echo "$BOARD" > "$OUT/BOARD.txt"
echo "Hex files in $OUT"
