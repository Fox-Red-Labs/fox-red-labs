#!/bin/bash
# Build one STM32-HAL-style program for the LP-MSPM33C321A (Cortex-M33, hard float) against the shim. build.sh hands BOARD=mspm33c321a to this script.
#   build_mspm33.sh <out-name> <syscfg> <main-source-dir-or-file...> [-DFLAGS] [-Iinclude-dirs]
# Output: out/<name>/<name>.out. Needs the MSPM33 SDK, TI Arm Clang and SysConfig 1.28 (found like frl finds them). Never touches a board.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"
TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"
STARTUP="$SDK/source/ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c"
NAME="$1"; SYSCFG="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"; shift 2
OUT="${OUT:-$HERE/out}/$NAME"; GEN="$OUT/gen"; rm -rf "$OUT"; mkdir -p "$GEN"
SC=""; for d in "${SYSCONFIG_DIR:-}" /Applications/ti/sysconfig_1.28.0 /Volumes/Seagate/ti/sysconfig_1.28.0; do [ -x "$d/sysconfig_cli.sh" ] && SC="$d/sysconfig_cli.sh" && break; done
[ -n "$SC" ] || { echo "SysConfig 1.28.x not found: set SYSCONFIG_DIR"; exit 2; }
"$SC" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$GEN" "$SYSCFG" > "$OUT/sysconfig.log" 2>&1 || { tail -5 "$OUT/sysconfig.log"; exit 1; }
# The boot jump (fr_app_valid, fr_jump_to_app) is compiled with this chip's bounds: 1 MB flash at 0x10000000, 256 kB SRAM at 0x30000000 (the Secure alias every image here links to; the core boots Secure). fr_jump_to_bsl is G3519-only.
# Objects link in compile order: a glob (o*.o) sorts o10.o before o2.o, and with more than 9 objects the startup file's weak SysTick_Handler then wins over the layer's.
# SysConfig writes --stack_size=256, too small for ST code that keeps buffers on the stack (printf, HAL_CRYP): STACK bytes (default 8192) from the top of the 256 kB SRAM
sed -E "s/^--stack_size=[0-9]+/--stack_size=${STACK:-8192}/" "$GEN/device_linker.cmd" > "$GEN/device_linker_big.cmd"
ARCH="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16"
SRCS=(); EXTRA=(); INCS=()
for a in "$@"; do case "$a" in -I*) EXTRA+=("-I$(cd "${a#-I}" && pwd)"); INCS+=("$(cd "${a#-I}" && pwd)");; -*) EXTRA+=("$a");; *) a="$(cd "$(dirname "$a")" && pwd)/$(basename "$a")"; if [ -d "$a" ]; then for f in "$a"/*.c; do SRCS+=("$f"); done; else SRCS+=("$a"); fi;; esac; done
CF="-O2 $ARCH @$GEN/device.opt -D__MSPM33C321A__ -DFR_SRAM_BASE=0x30000000u -DFR_SRAM_END=0x30040000u -DFR_FLASH_END=0x10100000u -I$GEN -I$HERE -I$HERE/include -include $HERE/stm32_hal_mspm0.h -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall -Wno-unused-function ${EXTRA[*]:-}"
python3 "$HERE/fwd_headers.py" "$OUT/fwd" "${SRCS[@]%/*}" ${INCS[@]+"${INCS[@]}"} > /dev/null
CF="$CF -I$OUT/fwd"
mkdir -p "$OUT/obj"; cd "$OUT/obj"
i=0; for f in "${SRCS[@]}" "$HERE/stm32_hal_mspm0.c" "$HERE/stm32_hal_compat.c" "$HERE/stm32_ll_mspm0.c" "$HERE/stm32_hal_extra.c" "$HERE/stm32_hal_cortex.c" "$HERE/stm32_hal_absent.c" "$HERE/stm32_hal_more.c" "$HERE/stm32_hal_boot.c" "$GEN/ti_msp_dl_config.c" "$STARTUP"; do
  i=$((i+1)); "$CC/bin/tiarmclang" $CF -c "$f" -o "o$i.o" 2>> "$OUT/build.log" || { grep -m12 "error" "$OUT/build.log"; exit 1; }
done
"$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 $(for k in $(seq 1 $i); do echo "o$k.o"; done) -l"$GEN/device.cmd.genlibs" "-L$SDK/source" "$GEN/device_linker_big.cmd" -Wl,-m,"$OUT/$NAME.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$OUT/$NAME.out" 2>> "$OUT/build.log" || { tail -12 "$OUT/build.log"; exit 1; }
"$CC/bin/tiarmsize" "$OUT/$NAME.out" | tail -2
grep -E '^ +(BCR_CONFIG|BSL_CONFIG) ' "$OUT/$NAME.map" | awk '$4!="00000000"{print "NONMAIN USED: do not flash"; exit 1}'
python3 "$HERE/image_proof.py" stamp "$OUT/$NAME.out"   # the runners flash only an image with this stamp
echo "built $OUT/$NAME.out"
