#!/bin/bash
# BUILD ONLY: builds the Class B style self tests for the LP-MSPM0C1104 into out/ and writes out/classb_c1104.bin
# (padded to 16 kB, CRC-16 patched into the last two bytes). Touches no probe. Env: STACK (bytes, default 192), OPT (default -Os).
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; SRC="$REPO/portability/classb-selftest/src"
eval "$(python3 "$REPO/tools/frl/toolenv.py" mspm0 | tr '\0' '\n' | sed 's/^/export /')"
SDK="$MSPM0_SDK_INSTALL_DIR"; CC="$TICLANG_ARMCOMPILER"; OUT="$HERE/out/classb"; STACK="${STACK:-192}"; OPT="${OPT:--Os}"
rm -rf "$OUT"; mkdir -p "$OUT/gen" "$OUT/o"
cp "$HERE/board/classb_c1104.syscfg" "$OUT/gen/"
"$SYSCONFIG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$OUT/gen" "$OUT/gen/classb_c1104.syscfg" > "$OUT/sysconfig.log" 2>&1 || { tail -5 "$OUT/sysconfig.log"; exit 1; }
LD="$SDK/examples/nortos/LP_MSPM0C1104/driverlib/gpio_toggle_output/ticlang/device_linker.cmd"
sed "s/--stack_size=64/--stack_size=$STACK/" "$LD" > "$OUT/device_linker.cmd"
CF=(-I"$OUT/gen" -I"$SRC" "@$OUT/gen/device.opt" "-I$SDK/source/third_party/CMSIS/Core/Include" "-I$SDK/source" -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall $OPT -gdwarf-3)
cd "$OUT"; : > build.log
for f in "$HERE/board/main.c" "$SRC/stl_cpu.c" "$SRC/stl_ram.c" "$SRC/stl_crc.c" "$SRC/stl_clock.c" "$SRC/stl_stack.c" "$SRC/stl_flow.c" "$OUT/gen/ti_msp_dl_config.c" \
         "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0c110x_ticlang.c"; do
  [ -f "$f" ] || f=$(find "$SDK/source/ti/devices/msp" -name startup_mspm0c110x_ticlang.c | head -1)
  "$CC/bin/tiarmclang" "${CF[@]}" -c "$f" -o "o/$(basename "$f" .c).o" >> build.log 2>&1 || { tail -15 build.log; exit 1; }
done
"$CC/bin/tiarmclang" -Wl,-u,_c_int00 o/*.o -ldevice.cmd.genlibs "-L$SDK/source" -L"$OUT/gen" device_linker.cmd -Wl,-m,classb_c1104.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o classb_c1104.out >> build.log 2>&1 || { tail -15 build.log; exit 1; }
"$CC/bin/tiarmsize" classb_c1104.out | tee "$HERE/logs/size.txt"
"$CC/bin/tiarmobjcopy" -O binary classb_c1104.out "$HERE/out/raw.bin"
python3 "$HERE/patch_crc.py" "$HERE/out/raw.bin" "$HERE/out/classb_c1104.bin"
grep -E " cb_res|stl_cpu_test_asm" classb_c1104.map | head -3
