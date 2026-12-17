#!/bin/bash
# bash build.sh   BUILD ONLY. Output: out/lcd-setup.out, out/size.txt
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; cd "$HERE"
. "$REPO/tools/frl/toolpaths.sh"
SYSCFG_TOOL="${SYSCONFIG_DIR:+$SYSCONFIG_DIR/sysconfig_cli.sh}"
[ -x "${SYSCFG_TOOL:-}" ] || SYSCFG_TOOL="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)"
CLANG="$CC/bin/tiarmclang"; O=out; G=out/gen; mkdir -p $O $G
if ! cmp -s board/lcd.syscfg $G/lcd.syscfg; then
  find $G -mindepth 1 -delete; cp board/lcd.syscfg $G/lcd.syscfg
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/lcd.syscfg" > out/sysconfig.log 2>&1 || { tail -8 out/sysconfig.log; exit 1; }
fi
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
CF="-Os $ARCH @$G/device.opt -w -ffunction-sections -fdata-sections -I$G -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source"
for f in app.c $G/ti_msp_dl_config.c; do "$CLANG" $CF -c $f -o $O/$(basename $f .c).o; done
"$CLANG" $CF -c $SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l222x_ticlang.c -o $O/startup.o
"$CLANG" $ARCH -Wl,-u,_c_int00 $O/app.o $O/ti_msp_dl_config.o $O/startup.o -Wl,--unused_section_elimination=on -Wl,--heap_size=0 -l$G/device.cmd.genlibs -L$SDK/source $G/device_linker.cmd \
  -Wl,-m,$O/lcd-setup.map -Wl,--rom_model -L"$CC/lib" -llibc.a -o $O/lcd-setup.out
"$CC/bin/tiarmsize" $O/lcd-setup.out | tee $O/size.txt
