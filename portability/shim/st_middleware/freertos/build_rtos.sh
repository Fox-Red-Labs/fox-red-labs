#!/bin/bash
# Build a program that uses ST's CMSIS-RTOS wrapper over the FreeRTOS kernel of TI's MSPM0 SDK, against the STM32 HAL layer. Builds only; the image is not flashed here.
#   BOARD=mspm0g3507|mspm0g3519 (default mspm0g3507)  MW=<folder fetch.sh filled>  WRAP=v1|v2 (default v1)  CUBE=STM32CubeG0|F4|F7 (default STM32CubeG0; which ST FreeRTOS package supplies the wrapper source)
#   build_rtos.sh <out-name> <syscfg> <source dir or file>... [-DFLAG] [-Iinclude dir]
#   v1: ST's cmsis_os.c (CMSIS-RTOS v1, osThreadDef and the like); v2st: ST's cmsis_os2.c; v2: ARM's CMSIS-FreeRTOS cmsis_os2.c (osThreadNew and the like)
#   Config: an -I folder holding a FreeRTOSConfig.h (the ST project's own Inc) wins; the layer's FreeRTOSConfig.h is the fallback.
#   NO_RTOS=1 (set to anything) leaves the kernel, wrapper and glue out: the same script then builds any ST-style program for either board (the FatFs and USB tests use it)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; LAYER="$HERE/../../stm32hal_on_mspm0"; REPO="$(cd "$HERE/../../../.." && pwd)"
. "$REPO/tools/frl/toolpaths.sh"
BOARD="${BOARD:-mspm0g3507}"; WRAP="${WRAP:-v1}"; CUBE="${CUBE:-STM32CubeG0}"; : "${MW:?MW = the folder st_middleware/fetch.sh filled}"
case "$BOARD" in mspm0g3507) STARTUP=startup_mspm0g350x_ticlang.c; PORTDEV=mspm0g350x;; mspm0g3519) STARTUP=startup_mspm0g351x_ticlang.c; PORTDEV=mspm0g351x;; *) echo "unknown BOARD $BOARD"; exit 1;; esac
NAME="$1"; SYSCFG="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"; shift 2
OUT="${OUT:-$HERE/out}/$NAME"; GEN="$OUT/gen"; rm -rf "$OUT"; mkdir -p "$GEN"
SC=$(ls -d /Applications/ti/sysconfig_1.2* | tail -1)
"$SC/nodejs/node" "$SC/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --output "$GEN" "$SYSCFG" > "$OUT/sysconfig.log" 2>&1 || { tail -5 "$OUT/sysconfig.log"; exit 1; }
K="$SDK/kernel/freertos/Source"; PORT="$K/portable/TI_ARM_CLANG/ARM_CM0"
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
SRCS=(); EXTRA=(); INCS=()
for a in "$@"; do case "$a" in -I*) EXTRA+=("-I$(cd "${a#-I}" && pwd)"); INCS+=("$(cd "${a#-I}" && pwd)");; -*) EXTRA+=("$a");; *) a="$(cd "$(dirname "$a")" && pwd)/$(basename "$a")"; if [ -d "$a" ]; then for f in "$a"/*.c; do case "$(basename "$f")" in system_stm32*|startup_*|syscalls.c|sysmem.c) ;; *) SRCS+=("$f");; esac; done; else SRCS+=("$a"); fi;; esac; done
if [ "$WRAP" = v1 ]; then
  WI=("-I$HERE/include" "-I$MW/mw/$CUBE-FreeRTOS/Source/CMSIS_RTOS"); WSRC="$OUT/cmsis_os_v1.c"; cp "$MW/mw/$CUBE-FreeRTOS/Source/CMSIS_RTOS/cmsis_os.c" "$WSRC"   # a copy, so that its quoted include of cmsis_os.h finds the layer's wrapper first
elif [ "$WRAP" = v2st ]; then   # ST's own CMSIS-RTOS v2 wrapper (the one an ST project carries), built against its own FreeRTOSConfig.h
  WSRC="$OUT/cmsis_os2_st.c"; cp "$MW/mw/$CUBE-FreeRTOS/Source/CMSIS_RTOS_V2/cmsis_os2.c" "$WSRC"
  WI=("-I$HERE/include/port_only" "-I$MW/mw/$CUBE-FreeRTOS/Source/CMSIS_RTOS_V2")
else
  WSRC="$OUT/cmsis_os2_patched.c"   # ARM's wrapper and headers first; ST's V2 folder only adds its cmsis_os.h (the v1 names over v2)
  WI=("-I$HERE/include/port_only" "-I$MW/upstream/CMSIS-FreeRTOS/CMSIS/RTOS2/FreeRTOS/Include" "-I$MW/upstream/CMSIS_5/CMSIS/RTOS2/Include" "-I$MW/mw/$CUBE-FreeRTOS/Source/CMSIS_RTOS_V2")
fi
if [ "$WRAP" = v2 ]; then   # ARM's file defines SysTick_Handler itself; an ST project defines its own (HAL_IncTick plus xPortSysTickHandler), so that block is switched off in a copy
  sed 's/^#if defined(SysTick)$/#if 0 \/\* SysTick_Handler left to the application, as CubeMX writes it \*\//' "$MW/upstream/CMSIS-FreeRTOS/CMSIS/RTOS2/FreeRTOS/Source/cmsis_os2.c" > "$WSRC"
fi
# flags and include folders live in an array so a path with a space stays one argument (ARCH is a fixed list of words)
CF=(-O2 $ARCH "@$GEN/device.opt" "-I$GEN" "-I$LAYER" "-I$LAYER/include" -include "$LAYER/stm32_hal_mspm0.h" -include "$HERE/fr_rtos_port.h" "-I$SDK/source/third_party/CMSIS/Core/Include" "-I$SDK/source" -gdwarf-3 -Wall -Wno-unused-function -Wno-unused-variable ${EXTRA[@]+"${EXTRA[@]}"})
python3 "$LAYER/fwd_headers.py" "$OUT/fwd" "${SRCS[@]%/*}" ${INCS[@]+"${INCS[@]}"} > /dev/null
CF+=("-I$OUT/fwd" "${WI[@]}" "-I$K/include" "-I$PORT" "-I$HERE")   # the layer's FreeRTOSConfig.h is last on the path
CXXF=(); [ -n "${FR_CXXFLAGS:-}" ] && CXXF=($FR_CXXFLAGS)   # C++ only: a .cpp, .cc or .cxx source also gets these; C sources never do
mkdir -p "$OUT/obj"; cd "$OUT/obj"
RT=(); [ -n "${NO_RTOS:-}" ] || RT=("$WSRC" "$HERE/fr_rtos_glue.c" "$K/tasks.c" "$K/queue.c" "$K/list.c" "$K/timers.c" "$K/event_groups.c" "$K/portable/MemMang/heap_4.c" "$PORT/portasm.c")
i=0; BIN="$CC/bin/tiarmclang"
build() { local x=(); case "$1" in *.cpp|*.cc|*.cxx) x=(${CXXF[@]+"${CXXF[@]}"});; esac; i=$((i+1)); "$BIN" "${CF[@]}" ${x[@]+"${x[@]}"} "${@:2}" -c "$1" -o "o$i.o" 2>> "$OUT/build.log" || { grep -m8 "error" "$OUT/build.log"; exit 1; }; }
for f in "${SRCS[@]}"; do build "$f"; done
# the layer compiles some code only for a program that calls it (encoder, injected ADC, VREFBUF, break): the same scan build.sh runs
FEAT=(); . "$LAYER/feature_scan.sh"; fr_feature_scan "$("$CC/bin/tiarmnm" o*.o | awk '{print $NF}' | sort -u)"
for f in "$LAYER/stm32_hal_mspm0.c" "$LAYER/stm32_hal_compat.c" "$LAYER/stm32_ll_mspm0.c" "$LAYER/stm32_hal_extra.c" "$LAYER/stm32_hal_cortex.c" "$GEN/ti_msp_dl_config.c" "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$STARTUP" \
         ${RT[@]+"${RT[@]}"}; do build "$f" ${FEAT[@]+"${FEAT[@]}"}; done
[ -n "${NO_RTOS:-}" ] || build "$PORT/port.c" -DSysTick_Handler=xPortSysTickHandler      # the tick handler gets the name ST's osSystickHandler calls
"$BIN" $ARCH -Wl,-u,_c_int00 $(for k in $(seq 1 $i); do echo "o$k.o"; done) -l"$GEN/device.cmd.genlibs" "-L$SDK/source" "$GEN/device_linker.cmd" -Wl,-m,"$OUT/$NAME.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$OUT/$NAME.out" 2>> "$OUT/build.log" || { tail -8 "$OUT/build.log"; exit 1; }
[ -s "$OUT/$NAME.out" ] || { echo "link produced no image"; exit 1; }
python3 "$LAYER/image_proof.py" stamp "$OUT/$NAME.out"
"$CC/bin/tiarmsize" "$OUT/$NAME.out" | tail -2
echo "built $OUT/$NAME.out"
