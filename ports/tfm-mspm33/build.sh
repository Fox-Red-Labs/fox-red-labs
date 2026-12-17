#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Build the SDK's TF-M "empty" example for the LP-MSPM33C321A in two phases (secure, then non-secure).
# BUILD ONLY: never touches a probe or a board.
# Env: SDK_ROOT (default: mspm33_sdk_1_04_00_00 under /Applications/ti or ~/ti), CROSS_COMPILE (prefix of arm-none-eabi-gcc, default: found on PATH),
#      SCRATCH (work folder, default ~/tfm-mspm33-scratch),
#      VENV (python venv with TF-M's tools/requirements.txt; default $SCRATCH/venv), BUILD_DIR (default $SCRATCH/build).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
SDK_ROOT="${SDK_ROOT:-}"
if [ -z "$SDK_ROOT" ]; then for d in /Applications/ti ~/ti; do [ -d "$d/mspm33_sdk_1_04_00_00" ] && SDK_ROOT="$d/mspm33_sdk_1_04_00_00" && break; done; fi
[ -d "$SDK_ROOT" ] || { echo "MSPM33 SDK 1.04.00.00 not found: set SDK_ROOT"; exit 1; }
SCRATCH="${SCRATCH:-$HOME/tfm-mspm33-scratch}"
VENV="${VENV:-$SCRATCH/venv}"; BUILD_DIR="${BUILD_DIR:-$SCRATCH/build}"
CROSS_COMPILE="${CROSS_COMPILE:-$(dirname "$(command -v arm-none-eabi-gcc)")/arm-none-eabi}"
# GCC 14 makes an implicit declaration an error; the SDK startup file calls SystemInit without declaring it (SDK asks GCC 12.2 or newer).
CFLAGS_EXTRA="${CFLAGS_EXTRA--Wno-error=implicit-function-declaration}"
export PATH="$VENV/bin:$PATH"
TFM="$SDK_ROOT/source/third_party/trusted-firmware-m"
EX="${EX:-$SDK_ROOT/examples/nortos/LP_MSPM33C321A/trusted-firmware-m/empty}"
COMMON=(-DTFM_TOOLCHAIN_FILE="$TFM/toolchain_GNUARM.cmake" -DCROSS_COMPILE="$CROSS_COMPILE" -DTI_SDK_PATH="$SDK_ROOT"
        -DTFM_PLATFORM=ti/LP_MSPM33C321A -DTFM_SYSTEM_PROCESSOR=cortex-m33 -DTFM_SYSTEM_ARCHITECTURE=armv8-m.main
        -DTFM_SYSTEM_DSP=OFF -DCONFIG_TFM_ENABLE_FP=OFF "-DCMAKE_C_FLAGS=$CFLAGS_EXTRA")
# NS_ONLY=1 rebuilds only the non-secure app (our test program from src/main_ns.c) against an existing secure build.
# NS_APP=sdk builds the SDK example unchanged; default builds our test program.
mkdir -p "$HERE/logs"
if [ "${NS_ONLY:-0}" != 1 ]; then rm -rf "$BUILD_DIR"; fi; mkdir -p "$BUILD_DIR"
if [ "${NS_APP:-ours}" = ours ]; then
  NSB=ns-ours; EXD="$BUILD_DIR/$NSB-src"; rm -rf "$EXD"; mkdir -p "$EXD"; cp "$EX/CMakeLists.txt" "$EX/syscalls_stub.c" "$EXD/"; cp "$HERE/src/main_ns.c" "$EXD/"; EX="$EXD"
else NSB=ns; fi
[ "${NS_ONLY:-0}" = 1 ] || cmake -S "$TFM" -B "$BUILD_DIR/spe" "${COMMON[@]}" -DCMAKE_BUILD_TYPE=Release > "$BUILD_DIR/spe-config.log" 2>&1 || { echo "SPE CONFIGURE FAILED"; tail -15 "$BUILD_DIR/spe-config.log"; exit 1; }
[ "${NS_ONLY:-0}" = 1 ] || cmake --build "$BUILD_DIR/spe" --target install -- -j4 > "$BUILD_DIR/spe-build.log" 2>&1 || { echo "SPE BUILD FAILED"; grep -E "error|Error" "$BUILD_DIR/spe-build.log" | head; exit 1; }
cmake -S "$EX" -B "$BUILD_DIR/$NSB" -DCONFIG_SPE_PATH="$BUILD_DIR/spe/api_ns" -DTFM_TOOLCHAIN_FILE="$BUILD_DIR/spe/api_ns/cmake/toolchain_ns_GNUARM.cmake" \
  -DCROSS_COMPILE="$CROSS_COMPILE" -DTI_SDK_PATH="$SDK_ROOT" -DTFM_PLATFORM=ti/LP_MSPM33C321A -DTFM_SYSTEM_PROCESSOR=cortex-m33 \
  -DTFM_SYSTEM_ARCHITECTURE=armv8-m.main -DTFM_SYSTEM_DSP=OFF -DCONFIG_TFM_ENABLE_FP=OFF "-DCMAKE_C_FLAGS=$CFLAGS_EXTRA" -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$BUILD_DIR/$NSB/bin" > "$BUILD_DIR/$NSB-config.log" 2>&1 || { echo "NS CONFIGURE FAILED"; tail -15 "$BUILD_DIR/$NSB-config.log"; exit 1; }
cmake --build "$BUILD_DIR/$NSB" --target tfm_ns -- -j4 > "$BUILD_DIR/$NSB-build.log" 2>&1 || { echo "NS BUILD FAILED"; grep -E "error|Error" "$BUILD_DIR/$NSB-build.log" | head; exit 1; }
cp "$BUILD_DIR/spe/bin/tfm_s.map" "$HERE/logs/tfm_s.map" 2>/dev/null
ls -l "$BUILD_DIR/spe/bin/tfm_s.bin" "$BUILD_DIR/$NSB/bin/tfm_ns.bin"
echo "built $BUILD_DIR"
