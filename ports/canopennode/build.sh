#!/bin/bash
# CANopenNode v4.1 on the LP-MSPM0G3519 with TI Arm Clang, MSPM0 SDK DriverLib, no RTOS. BUILD ONLY: never touches a probe or a board.
#   bash build.sh              -> out/canopen.out, canopen.map, build.log, size.txt
# Env: OPT (default -Os), SDK, CC (TI Arm Clang folder), SYSCONFIG (sysconfig_cli.sh).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; CON="$REPO/third-party/canopennode"
OPT="${OPT:--Os}"; STACK="${STACK:-2048}"
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG="${SYSCONFIG:-$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)}" || exit 2   # SysConfig 1.28.x; SYSCONFIG or FRL_SYSCONFIG overrides
B="$HERE/out"; G="$B/gen"; rm -rf "$B/o"; mkdir -p "$B/o" "$G"
python3 "$HERE/board/gen_od.py" >/dev/null || exit 1
"$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/board/canopen.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
COMMON=(-mthumb -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft "@$G/device.opt" -I"$G" -I"$HERE/board" -I"$CON" -I"$CON/example" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -std=gnu11 -Wall -Wno-unused-function -Werror=implicit-function-declaration-ffunction-sections -fdata-sections -DCO_USE_GLOBALS)
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g351x_ticlang.c" -o o/startup.o
for f in "$HERE/board/main.c" "$HERE/board/CO_driver.c" "$HERE/board/OD.c" "$CON/example/CO_storageBlank.c" "$CON/storage/CO_storage.c" "$CON/CANopen.c" \
         "$CON"/301/CO_ODinterface.c "$CON"/301/CO_NMT_Heartbeat.c "$CON"/301/CO_HBconsumer.c "$CON"/301/CO_Emergency.c "$CON"/301/CO_SDOserver.c \
         "$CON"/301/CO_SDOclient.c "$CON"/301/CO_TIME.c "$CON"/301/CO_SYNC.c "$CON"/301/CO_PDO.c "$CON"/301/CO_fifo.c "$CON"/301/crc16-ccitt.c; do
  cc1 "$OPT" "${COMMON[@]}" -c "$f" -o "o/$(basename "${f%.c}").o"
done
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > linker.cmd
if [ $ok = 1 ]; then
  "$CLANG" -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,canopen.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o canopen.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' canopen.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
sz() { python3 -c "import re,sys;m=open('canopen.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
read RAMLEN RAMUSED <<< "$(sz SRAM_BANK0)"; read FLLEN FLUSED <<< "$(sz FLASH)"
echo "mspm0g3519 canopennode opt=$OPT flash_used=$FLUSED flash_len=$FLLEN ram_used=$RAMUSED ram_len=$RAMLEN stack_bytes=$STACK" | tee size.txt
"$CC/bin/tiarmsize" canopen.out | tee -a size.txt
echo "built $B/canopen.out"
