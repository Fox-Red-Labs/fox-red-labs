#!/bin/bash
# isotp-c on the LP-MSPM0G3519 with TI Arm Clang, MSPM0 SDK DriverLib, no RTOS. BUILD ONLY: never touches a probe or a board.
#   bash build.sh              -> out/isotp.out, isotp.map, build.log, size.txt
# The board layer (bsp.c/bsp.h) and the SysConfig file are shared with ports/libcanard/board.
# Env: OPT (default -Os), STACK (default 3072), SDK, CC (TI Arm Clang folder), SYSCONFIG (sysconfig_cli.sh).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; LIB="$REPO/third-party/isotp-c"; SHARED="$REPO/ports/libcanard/board"
OPT="${OPT:--Os}"; STACK="${STACK:-3072}"
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG="${SYSCONFIG:-$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)}" || exit 2   # SysConfig 1.28.x; SYSCONFIG or FRL_SYSCONFIG overrides
B="$HERE/out"; G="$B/gen"; S="$B/src"; rm -rf "$B/o" "$S"; mkdir -p "$B/o" "$G" "$S"
# The library's sources next to this port's isotp_config.h (a quoted include finds the file beside the includer first).
cp "$LIB/isotp.c" "$LIB/isotp.h" "$LIB/isotp_defines.h" "$LIB/isotp_user.h" "$S/"; cp "$HERE/board/isotp_config.h" "$S/"
"$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$SHARED/can_loopback.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
COMMON=(-mthumb -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft "@$G/device.opt" -I"$G" -I"$SHARED" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -std=gnu11 -Wall -Wno-unused-function -ffunction-sections -fdata-sections)
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g351x_ticlang.c" -o o/startup.o
cc1 "$OPT" "${COMMON[@]}" -c "$SHARED/bsp.c" -o o/bsp.o
cc1 "$OPT" "${COMMON[@]}" -I"$S" -c "$HERE/board/main.c" -o o/main.o
cc1 "$OPT" "${COMMON[@]}" -I"$S" -DNDEBUG -c "$S/isotp.c" -o o/isotp.o   # NDEBUG: the library's assert() would pull in the C library's stdio
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > linker.cmd
if [ $ok = 1 ]; then
  "$CLANG" -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,isotp.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o isotp.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' isotp.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
sz() { python3 -c "import re,sys;m=open('isotp.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
read RAMLEN RAMUSED <<< "$(sz SRAM_BANK0)"; read FLLEN FLUSED <<< "$(sz FLASH)"
echo "mspm0g3519 isotp-c opt=$OPT flash_used=$FLUSED flash_len=$FLLEN ram_used=$RAMUSED ram_len=$RAMLEN stack_bytes=$STACK" | tee size.txt
"$CC/bin/tiarmsize" isotp.out | tee -a size.txt
echo "built $B/isotp.out"
