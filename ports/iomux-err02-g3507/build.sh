#!/bin/bash
# IOMUX_ERR_02 probe for the LP-MSPM0G3507 with TI Arm Clang, MSPM0 SDK DriverLib, no RTOS. BUILD ONLY: never touches a probe or a board.
#   bash build.sh                  -> out-80mhz/iomux.out (CPU 80 MHz from the PLL) and out-32mhz/iomux.out (CPU 32 MHz default)
#   VARIANT=80mhz bash build.sh    -> one of them
#   MAIN=main2.c TAG=mix bash build.sh -> out-80mhz-mix/ and out-32mhz-mix/ from board/main2.c (writes mixed with reads)
# Env: SDK, CC (TI Arm Clang folder) come from tools/frl/toolpaths.sh; SYSCONFIG overrides the sysconfig_cli.sh path.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
. "$REPO/tools/frl/toolpaths.sh"
CLANG="$CC/bin/tiarmclang"
SYSCFG="${SYSCONFIG:-$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)}" || exit 2
build() {
  V="$1"; B="$HERE/out-$V${TAG:+-$TAG}"; G="$B/gen"; rm -rf "$B"; mkdir -p "$B/o" "$G"
  "$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/board/iomux-$V.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; return 1; }
  COMMON=(-mthumb -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft "@$G/device.opt" -I"$G" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -std=gnu11 -Wall -Os -ffunction-sections -fdata-sections)
  cd "$B"; : > build.log; ok=1
  cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
  cc1 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
  cc1 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c" -o o/startup.o
  cc1 "${COMMON[@]}" -c "$HERE/board/${MAIN:-main.c}" -o o/main.o
  if [ $ok = 1 ]; then
    "$CLANG" -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" "$G/device_linker.cmd" \
      -Wl,-m,iomux.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o iomux.out >> build.log 2>&1 || ok=0
  fi
  if [ $ok = 0 ]; then echo "BUILD FAILED ($V)"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; return 1; fi
  grep -E '^ +(BCR|BSL)_CONFIG ' iomux.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || return 1
  echo "cpuclk $(grep -h 'define CPUCLK_FREQ' "$G/ti_msp_dl_config.h" | awk '{print $3}')" | tee size.txt
  "$CC/bin/tiarmsize" iomux.out | tee -a size.txt
}
for v in ${VARIANT:-80mhz 32mhz}; do build "$v" || exit 1; done
