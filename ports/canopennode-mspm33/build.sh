#!/bin/bash
# CANopenNode v4.1 on the LP-MSPM33C321A with TI Arm Clang, MSPM33 SDK DriverLib, no RTOS, one plain (non-TrustZone) image. BUILD ONLY: never touches a probe or a board.
# Shares the LP-MSPM0G3519 port's driver, dictionary and main.c (ports/canopennode/board); only the SysConfig file and the build flags are this chip's.
#   bash build.sh              -> out/canopen.out, canopen.map, build.log, size.txt
# Env: OUTDIR (default out), OPT (default -Os), STACK (bytes, default 2048), SYSCONFIG_DIR (SysConfig 1.28.x folder).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; CON="$REPO/third-party/canopennode"
SHARE="$REPO/ports/canopennode/board"
OPT="${OPT:--Os}"; STACK="${STACK:-2048}"
TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"   # SDK (MSPM33) and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; for d in "${SYSCONFIG_DIR:-}" /Applications/ti/sysconfig_1.28.0 /Volumes/Seagate/ti/sysconfig_1.28.0; do [ -x "$d/sysconfig_cli.sh" ] && SYSCFG_TOOL="$d/sysconfig_cli.sh" && break; done
[ -n "$SYSCFG_TOOL" ] || { echo "SysConfig 1.28.x not found: set SYSCONFIG_DIR" >&2; exit 2; }
B="${OUTDIR:-$HERE/out}"; G="$B/gen"; rm -rf "$B/o" "$G"; mkdir -p "$B/o" "$G"
# main.c is the G3519 file with three lines changed: the banner, and the tick reload and the microsecond count taken from the clock SysConfig set
# (32000 -> CPUCLK_FREQ / 1000, and 32 ticks a microsecond -> CPUCLK_FREQ / 1000000). At 32 MHz the compiled values are the same.
sed -e 's/LP-MSPM0G3519, MCAN/LP-MSPM33C321A, MCAN/' -e 's/SysTick_Config(32000U)/SysTick_Config(CPUCLK_FREQ \/ 1000U)/' -e 's/(31999U - v) \/ 32U/(CPUCLK_FREQ \/ 1000U - 1U - v) \/ (CPUCLK_FREQ \/ 1000000U)/' "$SHARE/main.c" > "$G/main.c"
"$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/board/canopen.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
# Internal loopback needs no pin: remove the two CAN pin-mux calls so PA26 and PA27 are never configured (as mspm33c321a/mcan-sdk-issues does).
python3 - "$G/ti_msp_dl_config.c" <<'PY' || exit 1
import re,sys
p=sys.argv[1]; t=open(p).read()
t2=re.sub(r"\n\s*DL_GPIO_initPeripheral(Output|Input)Function\(\s*GPIO_MCAN0_IOMUX_CAN_[TR]X, GPIO_MCAN0_IOMUX_CAN_[TR]X_FUNC\);","",t)
assert t2!=t, "CAN pin-mux lines not found"
open(p,"w").write(t2)
PY
COMMON=(-mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 "@$G/device.opt" -I"$G" -I"$SHARE" -I"$CON" -I"$CON/example" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -std=gnu11 -Wall -Wno-unused-function -Werror=implicit-function-declaration -ffunction-sections -fdata-sections -DCO_USE_GLOBALS)
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c" -o o/startup.o
for f in "$G/main.c" "$SHARE/CO_driver.c" "$SHARE/OD.c" "$CON/example/CO_storageBlank.c" "$CON/storage/CO_storage.c" "$CON/CANopen.c" \
         "$CON"/301/CO_ODinterface.c "$CON"/301/CO_NMT_Heartbeat.c "$CON"/301/CO_HBconsumer.c "$CON"/301/CO_Emergency.c "$CON"/301/CO_SDOserver.c \
         "$CON"/301/CO_SDOclient.c "$CON"/301/CO_TIME.c "$CON"/301/CO_SYNC.c "$CON"/301/CO_PDO.c "$CON"/301/CO_fifo.c "$CON"/301/crc16-ccitt.c; do
  cc1 "$OPT" "${COMMON[@]}" -c "$f" -o "o/$(basename "${f%.c}").o"
done
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > linker.cmd
if [ $ok = 1 ]; then
  "$CLANG" -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,canopen.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o canopen.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' canopen.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
sz() { python3 -c "import re,sys;m=open('canopen.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
read RAMLEN RAMUSED <<< "$(sz SRAM)"; read FLLEN FLUSED <<< "$(sz FLASH)"
echo "mspm33c321a canopennode opt=$OPT flash_used=$FLUSED flash_len=$FLLEN ram_used=$RAMUSED ram_len=$RAMLEN stack_bytes=$STACK" | tee size.txt
"$CC/bin/tiarmsize" canopen.out | tee -a size.txt
echo "built $B/canopen.out"
