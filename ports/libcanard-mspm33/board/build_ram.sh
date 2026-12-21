# Shared by ports/libcanard-mspm33 and ports/isotp-c-mspm33: sourced, not run. Finds the tools, runs SysConfig and links a program that lives in RAM only.
# The caller sets B (output folder), then uses cc1 and link_ram.
TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"   # SDK (MSPM33) and CC
CLANG="$CC/bin/tiarmclang"; SYSCFG_TOOL=""
for d in "${SYSCONFIG_DIR:-}" /Applications/ti/sysconfig_1.28.0; do [ -x "$d/sysconfig_cli.sh" ] && SYSCFG_TOOL="$d/sysconfig_cli.sh" && break; done
[ -n "$SYSCFG_TOOL" ] || { echo "SysConfig 1.28.x not found: set SYSCONFIG_DIR" >&2; exit 2; }
G="$B/gen"; rm -rf "$B"; mkdir -p "$B/o" "$G"; : > "$B/build.log"; ok=1
"$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$REPO/ports/libcanard-mspm33/board/mcan.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
python3 - "$G/ti_msp_dl_config.c" "$G/device_linker.cmd" "$B/ram.cmd" <<'PY' || exit 1
import re, sys
p = sys.argv[1]; t = open(p).read()      # internal loopback needs no pin: the two CAN pin-mux calls go, so PA26 and PA27 are never configured
t2 = re.sub(r"\n\s*DL_GPIO_initPeripheral(Output|Input)Function\(\s*GPIO_MCAN0_IOMUX_CAN_[TR]X, GPIO_MCAN0_IOMUX_CAN_[TR]X_FUNC\);", "", t)
assert t2 != t, "CAN pin-mux lines not found"
open(p, "w").write(t2)
l = open(sys.argv[2]).read()             # every section that the SDK's file puts in flash goes to RAM; the flash region is removed, so a miss is a link error
l = re.sub(r"^\s*(FLASH|DATA|BCR_CONFIG|BSL_CONFIG)\s+\(.*\n", "", l, flags=re.M)
l = re.sub(r"^\s*\.(BCRConfig|BSLConfig|DataBank)\s*:.*\n", "", l, flags=re.M)
l = re.sub(r"\.TI\.ramfunc\s*:.*", ".TI.ramfunc   : palign(16) {} > SRAM", l)
l = l.replace("> 0x10000000", "> 0x30000000").replace("> FLASH", "> SRAM")
l = re.sub(r"--stack_size=\d+", "--stack_size=4096", l)
assert "FLASH" not in l
open(sys.argv[3], "w").write(l)
PY
ARCH=(-mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16)
COMMON=("${ARCH[@]}" "@$G/device.opt" -I"$G" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -std=gnu11 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Werror=implicit-function-declaration -ffunction-sections -fdata-sections)
cc1() { echo "$CLANG $*" >> "$B/build.log"; "$CLANG" "$@" >> "$B/build.log" 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o "$B/o/ti_msp_dl_config.o"
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c" -o "$B/o/startup.o"
link_ram() {   # link_ram <name>
  [ $ok = 1 ] && { "$CLANG" "${ARCH[@]}" -Wl,-u,_c_int00 "$B"/o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" "$B/ram.cmd" \
    "-Wl,-m,$B/$1.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$B/$1.out" >> "$B/build.log" 2>&1 || ok=0; }
  [ $ok = 1 ] || { echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" "$B/build.log" | head -30; exit 1; }
  USED=$(grep -E '^ +SRAM ' "$B/$1.map" | awk '{print $4}')
  echo "mspm33c321a $1 ram_used=$((16#$USED)) ram_len=262143 stack_bytes=4096 warnings=$(grep -c 'warning:' "$B/build.log") flash_used=0" | tee "$B/size.txt"
  "$CC/bin/tiarmsize" "$B/$1.out" | tee -a "$B/size.txt"; echo "built $B/$1.out"
}
