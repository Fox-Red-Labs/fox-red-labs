#!/bin/bash
# Build one STM32-HAL-style program for an LP-MSPM0 board against the shim, from the terminal.
#   BOARD=mspm0g3507|mspm0g5187|mspm0g3519|mspm0l2228|mspm0l1306|mspm0c1104 (default mspm0g3507) build.sh <out-name> <syscfg> <main-source-dir-or-file...> [-DFLAGS] [-Iinclude-dirs]
# Header names ST's sources include (stm32g0xx_hal_uart.h, stm32g0xx_ll_gpio.h and the like) are forwarded to the shim by fwd_headers.py.
# Output: out/<name>/<name>.out. Needs the MSPM0 SDK and TI Arm Clang (found like frl finds them).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"
[ "${BOARD:-}" = mspm33c321a ] && exec "$HERE/build_mspm33.sh" "$@"   # the Cortex-M33 board has its own script
. "$REPO/tools/frl/toolpaths.sh"
BOARD="${BOARD:-mspm0g3507}"
SMALL=""; SMALLF=()
case "$BOARD" in mspm0g3507) STARTUP=startup_mspm0g350x_ticlang.c;; mspm0g5187) STARTUP=startup_mspm0g518x_ticlang.c;; mspm0g3519) STARTUP=startup_mspm0g351x_ticlang.c;; mspm0l2228) STARTUP=startup_mspm0l222x_ticlang.c;; mspm0l1306) STARTUP=startup_mspm0l130x_ticlang.c; SMALL=1; SMALLF=(-DFR_SMALL=1 -DFR_BOARD_L1306=1);; mspm0c1104) STARTUP=startup_mspm0c110x_ticlang.c; SMALL=1; SMALLF=(-DFR_SMALL=1 -DFR_BOARD_C1104=1 -DFR_TINY=1);; *) echo "unknown BOARD $BOARD"; exit 1;; esac
NAME="$1"; SYSCFG="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"; shift 2
OUT="${OUT:-$HERE/out}/$NAME"; GEN="$OUT/gen"; rm -rf "$OUT"; mkdir -p "$GEN"
SC=${FRL_SYSCONFIG_DIR:-$(ls -d /Applications/ti/sysconfig_1.2* | tail -1)}
"$SC/nodejs/node" "$SC/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --output "$GEN" "$SYSCFG" > "$OUT/sysconfig.log" 2>&1 || { tail -5 "$OUT/sysconfig.log"; exit 1; }
if [ -n "${FR_APP_OFFSET:-}" ]; then   # link the program at a flash offset (an application behind a bootloader): FR_APP_OFFSET=0x8000 moves the vector table and the code there
  python3 - "$GEN/device_linker.cmd" "$FR_APP_OFFSET" <<'PYEOF'
import re, sys
p, off = sys.argv[1], int(sys.argv[2], 0)
t = open(p).read()
m = re.search(r"(FLASH\s*\(RX\)\s*:\s*origin = )0x[0-9A-Fa-f]+(, length = )(0x[0-9A-Fa-f]+)", t)
t = t.replace(m.group(0), "%s0x%08X%s0x%08X" % (m.group(1), off, m.group(2), int(m.group(3), 16) - off))
t = t.replace(".intvecs:   > 0x00000000", ".intvecs:   > 0x%08X" % off)
open(p, "w").write(t)
PYEOF
fi
[ -n "${FR_STACK:-}" ] && sed -i '' "s/--stack_size=[0-9]*/--stack_size=$FR_STACK/" "$GEN/device_linker.cmd"   # the small boards' SysConfig stack (64 bytes on the C1104) is too small for printf-style code
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
SRCS=(); EXTRA=(${SMALLF[@]+"${SMALLF[@]}"}); INCS=(); OPT="${FR_OPT:-${SMALL:+-Os}}"; OPT="${OPT:--O2}"
for a in "$@"; do case "$a" in -I*) EXTRA+=("-I$(cd "${a#-I}" && pwd)"); INCS+=("$(cd "${a#-I}" && pwd)");; -*) EXTRA+=("$a");; *) a="$(cd "$(dirname "$a")" && pwd)/$(basename "$a")"; if [ -d "$a" ]; then for f in "$a"/*.c; do SRCS+=("$f"); done; else SRCS+=("$a"); fi;; esac; done
# flags live in arrays so a path with a space stays one argument (ARCH is a fixed list of words)
CF=("$OPT" $ARCH "@$GEN/device.opt" "-I$GEN" "-I$HERE" "-I$HERE/include" -include "$HERE/stm32_hal_mspm0.h" "-I$SDK/source/third_party/CMSIS/Core/Include" "-I$SDK/source" -gdwarf-3 -Wall -Wno-unused-function)
[ -n "$SMALL" ] && CF+=(-ffunction-sections -fdata-sections)
CF+=(${EXTRA[@]+"${EXTRA[@]}"})
python3 "$HERE/fwd_headers.py" "$OUT/fwd" "${SRCS[@]%/*}" ${INCS[@]+"${INCS[@]}"} > /dev/null
CF+=("-I$OUT/fwd")
CXXF=(); [ -n "${FR_CXXFLAGS:-}" ] && CXXF=($FR_CXXFLAGS)   # C++ only: a .cpp, .cc or .cxx source also gets these (-std=gnu++14 -fno-exceptions and the like); C sources never do
mkdir -p "$OUT/obj"; cd "$OUT/obj"
i=0
cc1() { local x=(); case "$1" in *.cpp|*.cc|*.cxx) x=(${CXXF[@]+"${CXXF[@]}"});; */ti_msp_dl_config.c) x=(-DFR_SDK_CONFIG_TU);; esac; i=$((i+1)); "$CC/bin/tiarmclang" "${CF[@]}" ${x[@]+"${x[@]}"} ${FEAT[@]+"${FEAT[@]}"} -c "$1" -o "o$i.o" 2>> "$OUT/build.log" || { grep -m8 "error" "$OUT/build.log"; exit 1; }; }
FEAT=()
for f in "${SRCS[@]}"; do cc1 "$f"; done
if [ -n "$SMALL" ]; then   # small boards: a vector handler stays in the image only when the program calls what needs it (SIZES.md); the program's own objects say what it calls
  SYMS="$("$CC/bin/tiarmnm" o*.o | awk '{print $NF}' | sort -u)"; has() { grep -Eq "$1" <<< "$SYMS"; }
  FEAT=(-DFR_FEATURES_SCANNED=1)
  has '^HAL_UART_(Transmit|Receive)_(IT|DMA)$|^HAL_UART_Abort$|^HAL_UARTEx_' && FEAT+=(-DFR_WANT_UART_IRQ=1)
  has '^HAL_UART_(Transmit|Receive)_DMA$|^HAL_DMA_|^HAL_ADC_Start_DMA$' && FEAT+=(-DFR_WANT_DMA=1)
  has '^HAL_ADC_(Start|Stop)_(IT|DMA)$|^HAL_ADC_IRQHandler$' && FEAT+=(-DFR_WANT_ADC_IRQ=1)
  has '^HAL_TIM|^fr_tim_|^HAL_LPTIM|^fr_lptim' && FEAT+=(-DFR_WANT_TIM=1)
  has '^HAL_TIMEx_MasterConfigSynchronization$' && FEAT+=(-DFR_WANT_ADC_TRIG=1)   # a timer as the ADC trigger (stm32_hal_adc_trig.inc): the decode is built only when the program selects a trigger output
  has '^HAL_RTC|^fr_rtc' && FEAT+=(-DFR_WANT_RTC=1)
  has '^HAL_GPIO_EXTI|^EXTI|^HAL_NVIC_EnableIRQ$|^fr_nvic_enable$|^LL_EXTI' && FEAT+=(-DFR_WANT_GPIO_IRQ=1)
  echo "features: ${FEAT[*]}" > "$OUT/features.txt"
fi
# encoder mode, the injected ADC group, VREFBUF and break/lock are compiled into the layer only for a program that calls them (stm32_hal_enc.inc, stm32_hal_inj.inc); every other program compiles the same text as before
SYMS_ALL="$("$CC/bin/tiarmnm" o*.o | awk '{print $NF}' | sort -u)"
. "$HERE/feature_scan.sh"; fr_feature_scan "$SYMS_ALL"
BIG=(); [ -z "$SMALL" ] && BIG=("$HERE/stm32_hal_cortex.c" "$HERE/stm32_hal_absent.c" "$HERE/stm32_hal_more.c")   # the Cortex MPU, absent-module and LPTIM/DMA-callback layers: left out of the small boards (they use stm32_hal_lptim.h; SIZES.md)
for f in "$HERE/stm32_hal_mspm0.c" "$HERE/stm32_hal_compat.c" "$HERE/stm32_ll_mspm0.c" "$HERE/stm32_hal_extra.c" "$HERE/stm32_hal_boot.c" ${SMALL:+"$HERE/stm32_hal_small.c"} ${BIG[@]+"${BIG[@]}"} "$GEN/ti_msp_dl_config.c" "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$STARTUP"; do cc1 "$f"; done
"$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 $(for k in $(seq 1 $i); do echo "o$k.o"; done) -l"$GEN/device.cmd.genlibs" "-L$SDK/source" "$GEN/device_linker.cmd" -Wl,-m,"$OUT/$NAME.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$OUT/$NAME.out" 2>> "$OUT/build.log" || { tail -8 "$OUT/build.log"; exit 1; }
[ -s "$OUT/$NAME.out" ] || { echo "link produced no image"; exit 1; }
python3 "$HERE/image_proof.py" stamp "$OUT/$NAME.out"   # the runners flash only an image with this stamp
"$CC/bin/tiarmsize" "$OUT/$NAME.out" | tail -2
echo "built $OUT/$NAME.out"
