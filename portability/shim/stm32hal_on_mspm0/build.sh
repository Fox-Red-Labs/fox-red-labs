#!/bin/bash
# Build one STM32-HAL-style program for the LP-MSPM0G3507 against the shim, from the terminal.
#   build.sh <out-name> <syscfg> <main-source-dir-or-file...> [-DFLAGS] [-Iinclude-dirs]
# Output: out/<name>/<name>.out. Needs the MSPM0 SDK and TI Arm Clang (found like frl finds them).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"
. "$REPO/tools/frl/toolpaths.sh"
NAME="$1"; SYSCFG="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"; shift 2
OUT="${OUT:-$HERE/out}/$NAME"; GEN="$OUT/gen"; rm -rf "$OUT"; mkdir -p "$GEN"
SC=$(ls -d /Applications/ti/sysconfig_1.2* | tail -1)
"$SC/nodejs/node" "$SC/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --output "$GEN" "$SYSCFG" > "$OUT/sysconfig.log" 2>&1 || { tail -5 "$OUT/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
SRCS=(); EXTRA=()
for a in "$@"; do case "$a" in -I*) EXTRA+=("-I$(cd "${a#-I}" && pwd)");; -*) EXTRA+=("$a");; *) a="$(cd "$(dirname "$a")" && pwd)/$(basename "$a")"; if [ -d "$a" ]; then for f in "$a"/*.c; do SRCS+=("$f"); done; else SRCS+=("$a"); fi;; esac; done
CF="-O2 $ARCH @$GEN/device.opt -I$GEN -I$HERE -I$HERE/include -include $HERE/stm32_hal_mspm0.h -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall -Wno-unused-function ${EXTRA[*]}"
mkdir -p "$OUT/obj"; cd "$OUT/obj"
i=0; for f in "${SRCS[@]}" "$HERE/stm32_hal_mspm0.c" "$GEN/ti_msp_dl_config.c" "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c"; do
  i=$((i+1)); "$CC/bin/tiarmclang" $CF -c "$f" -o "o$i.o" 2>> "$OUT/build.log" || { grep -m8 "error" "$OUT/build.log"; exit 1; }
done
"$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 o*.o -l"$GEN/device.cmd.genlibs" "-L$SDK/source" "$GEN/device_linker.cmd" -Wl,-m,"$OUT/$NAME.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$OUT/$NAME.out" 2>> "$OUT/build.log" || { tail -8 "$OUT/build.log"; exit 1; }
"$CC/bin/tiarmsize" "$OUT/$NAME.out" | tail -2
echo "built $OUT/$NAME.out"
