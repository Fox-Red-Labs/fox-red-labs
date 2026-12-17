#!/bin/bash
# Build LVGL (third-party/lvgl) plus the RAM-framebuffer scene for the LP-MSPM0G3519 with TI Arm Clang. BUILD ONLY: never touches a board.
#   ports/lvgl-mspm0/build.sh            -> out/lvgl_ram.out, .map, size.txt
# Env: OPT (default -Os), MEM_KB (LVGL heap, default 24), STACK (bytes, default 4096), ROWS (strip height, default 20), SYSCFG (SysConfig folder).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; LVGL="$REPO/third-party/lvgl"
OPT="${OPT:--Os}"; MEM_KB="${MEM_KB:-24}"; STACK="${STACK:-4096}"; ROWS="${ROWS:-20}"
. "$REPO/tools/frl/toolpaths.sh"
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; for d in "${SYSCFG:-}" /Applications/ti/sysconfig_1.26.3 /Volumes/Seagate/ti/sysconfig_1.26.3 /Applications/ti/sysconfig_1.27.0; do [ -x "$d/sysconfig_cli.sh" ] && SYSCFG_TOOL="$d/sysconfig_cli.sh" && break; done
[ -n "$SYSCFG_TOOL" ] || { echo "SysConfig not found: set SYSCFG" >&2; exit 2; }
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
OUT="${OUT:-$HERE/out}"; G="$OUT/gen"; O="$OUT/o"; LO="$OUT/lvgl_o"; mkdir -p "$G" "$O" "$LO"
cp "$HERE/board/lvgl_ram.syscfg" "$G/"
if [ ! -f "$G/ti_msp_dl_config.c" ] || [ "$HERE/board/lvgl_ram.syscfg" -nt "$G/ti_msp_dl_config.c" ]; then
  "$SYSCFG_TOOL" -s "$SDK/.metadata/product.json" -d MSPM0G351X --compiler ticlang -o "$G" "$HERE/board/lvgl_ram.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
fi
DEFS="-DLV_CONF_INCLUDE_SIMPLE -DLV_MEM_SIZE=$((MEM_KB*1024))"
LVF="$OPT $ARCH $DEFS -I$HERE/board -I$LVGL -ffunction-sections -fdata-sections -w -gdwarf-3"
( cd "$LVGL/src"; find . -name '*.c' -not -path './drivers/*' -not -path './libs/*' | sort ) > "$OUT/lvgl_files.txt"
echo "$LVF $(shasum "$HERE/board/lv_conf.h" | cut -c1-12)" > "$LO/flags.new"
cmp -s "$LO/flags.new" "$LO/flags.txt" 2>/dev/null || rm -f "$LO"/lvgl_*.o
mv "$LO/flags.new" "$LO/flags.txt"
compile_one() { f="$1"; o="$LO/lvgl_$(echo "${f#./}" | tr '/' '_' | sed 's/\.c$/.o/')"; [ -f "$o" ] || "$CLANG" $LVF -c "$LVGL/src/${f#./}" -o "$o" || echo "FAIL $f" >> "$LO/fail.txt"; }
export -f compile_one; export CLANG LVF LVGL LO; rm -f "$LO/fail.txt"
xargs -P 6 -I{} bash -c 'compile_one {}' < "$OUT/lvgl_files.txt"
[ -f "$LO/fail.txt" ] && { echo "LVGL COMPILE FAILED"; cat "$LO/fail.txt"; exit 1; }
CF="$OPT $ARCH $DEFS -DDRAW_ROWS=$ROWS @$G/device.opt -I$G -I$HERE/board -I$LVGL -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -ffunction-sections -fdata-sections -gdwarf-3 -Wall"
for s in main scene; do "$CLANG" $CF -c "$HERE/board/$s.c" -o "$O/$s.o" || exit 1; done
"$CLANG" $CF -c "$G/ti_msp_dl_config.c" -o "$O/cfg.o" || exit 1
"$CLANG" $CF -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g351x_ticlang.c" -o "$O/st.o" || exit 1
# the two 64 kB SRAM banks are one contiguous 128 kB range (0x20200000 to 0x2021FFFF); join them so .bss can span both (bank 1 stays powered in RUN mode)
sed -e "s/--stack_size=[0-9]*/--stack_size=$STACK/" -e "s/^\(    SRAM_BANK0 .*length = \)0x00010000/\10x00020000/" -e "/^    SRAM_BANK1 /d" -e "s/SRAM_BANK1/SRAM_BANK0/g" "$G/device_linker.cmd" > "$OUT/linker.cmd"
"$CLANG" $ARCH -Wl,-u,_c_int00 "$O"/*.o "$LO"/lvgl_*.o -l"$G/device.cmd.genlibs" "-L$SDK/source" "$OUT/linker.cmd" \
  -Wl,-m,"$OUT/lvgl_ram.map" -Wl,--unused_section_elimination=on -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$OUT/lvgl_ram.out" > "$OUT/link.log" 2>&1 || { echo "LINK FAILED"; grep -iE "error|undefined|overflow|does not fit" "$OUT/link.log" | head; exit 1; }
grep -E '^ +(BCR|BSL)_CONFIG ' "$OUT/lvgl_ram.map" | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
"$CC/bin/tiarmsize" "$OUT/lvgl_ram.out" | tail -1 | tee "$OUT/size.txt"
echo "built $OUT/lvgl_ram.out"
