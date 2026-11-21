#!/bin/bash
# Build Lua 5.4.9 for the LP-MSPM33C321A (Cortex-M33, 160 MHz, 256 kB RAM) with TI Arm Clang and the MSPM33 SDK DriverLib, no RTOS.
# BUILD ONLY: never touches a probe or a board.
#   ports/lua/build.sh        -> $OUT/lua.out, lua.map, build.log, size.txt   (OUT default ./out-lua)
# Env: OPT (default -Os), CACHE=off (build a variant that switches both flash caches off after start-up; default leaves them on as TI's clock setup does), HEAP (bytes of C heap, default 163840), STACK (bytes, default 16384), SYSCONFIG_DIR, SDK, CC (TI Arm Clang folder).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; LUA="$REPO/third-party/lua/src"
OPT="${OPT:--Os}"; HEAP="${HEAP:-163840}"; STACK="${STACK:-16384}"
TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; for d in "${SYSCONFIG_DIR:-}" /Applications/ti/sysconfig_1.28.0 /Volumes/Seagate/ti/sysconfig_1.28.0; do [ -x "$d/sysconfig_cli.sh" ] && SYSCFG_TOOL="$d/sysconfig_cli.sh" && break; done
[ -n "$SYSCFG_TOOL" ] || { echo "SysConfig 1.28.x not found: set SYSCONFIG_DIR" >&2; exit 2; }
ARCH="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16"
OUT="${OUT:-$PWD/out-lua}"; B="$OUT"; G="$OUT/gen"; rm -rf "$B/o"; mkdir -p "$B/o" "$G"
if [ ! -f "$G/ti_msp_dl_config.c" ] || ! cmp -s "$HERE/board/lua.syscfg" "$G/lua.syscfg"; then
  rm -rf "$G"; mkdir -p "$G"; cp "$HERE/board/lua.syscfg" "$G/"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/board/lua.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
fi
python3 "$HERE/gen_scripts.py" "$B/scripts.c" "$HERE"/scripts/hello.lua "$HERE"/scripts/selftest.lua "$HERE"/scripts/blink.lua "$HERE"/scripts/bench.lua || exit 1
COMMON=(-mthumb $ARCH "@$G/device.opt" -I"$G" -I"$HERE/board" -I"$LUA" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -w -std=gnu11 -DFRL_HEAP_BYTES="$HEAP")
LUAF=(-include "$HERE/board/frl_lua.h" -DLUA_COMPAT_5_3=0 -ffunction-sections -fdata-sections)
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c" -o o/startup.o
BD=(); [ "${CACHE:-on}" = off ] && BD=(-DFRL_NOCACHE)
cc1 "$OPT" "${COMMON[@]}" ${BD[@]+"${BD[@]}"} -c "$HERE/board/board.c" -o o/board.o
cc1 "$OPT" "${COMMON[@]}" "${LUAF[@]}" -c "$HERE/board/main.c" -o o/main.o
cc1 "$OPT" "${COMMON[@]}" -c "$B/scripts.c" -o o/scripts.o
for f in lapi lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser lstate lstring ltable ltm lundump lvm lzio lauxlib lbaselib lcorolib lmathlib lstrlib ltablib lutf8lib; do
  cc1 "$OPT" "${COMMON[@]}" "${LUAF[@]}" -c "$LUA/$f.c" -o "o/$f.o"
done
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > linker.cmd
if [ $ok = 1 ]; then
  "$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -Wl,--heap_size=$HEAP -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,lua.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o lua.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' lua.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
sz() { python3 -c "import re,sys;m=open('lua.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
read RAMLEN RAMUSED <<< "$(sz SRAM)"; read FLLEN FLUSED <<< "$(sz FLASH)"
echo "mspm33c321a lua opt=$OPT flash_used=$FLUSED flash_len=$FLLEN ram_used=$RAMUSED ram_len=$RAMLEN heap_bytes=$HEAP stack_bytes=$STACK static_ram=$((RAMUSED-HEAP-STACK))" | tee size.txt
rm -rf o; echo "built $B/lua.out"
