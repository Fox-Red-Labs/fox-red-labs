#!/bin/bash
# CANopenNode v4.1 on the LP-AM13E230 with TI Arm Clang, AM13 SDK DriverLib, no RTOS. BUILD ONLY: never touches a probe or a board.
# Shares the LP-MSPM0G3519 port's dictionary, main.c and driver header (ports/canopennode/board); the SysConfig file, the MCAN driver and the
# name shim (ti_msp_dl_config.h) are this chip's.
#   bash build.sh              -> out/canopen.out, canopen.map, build.log, size.txt
# Env: OUTDIR (default out), OPT (default -Os), STACK (bytes, default 2048), FRL_AM13_SDK, FRL_TICLANG, FRL_SYSCONFIG (the paths frl uses).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; CON="$REPO/third-party/canopennode"
SHARE="$REPO/ports/canopennode/board"
OPT="${OPT:--Os}"; STACK="${STACK:-2048}"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
SDK="$(tp am13_sdk --path)" || exit 2
CC="$(tp ticlang --path)" || exit 2
SYSCFG_PATH="${SYSCFG_PATH:-$(dirname "$(tp sysconfig --version 1.28.0)")}"; NODE="$SYSCFG_PATH/nodejs/node"
CLANG="$CC/bin/tiarmclang"
B="${OUTDIR:-$HERE/out}"; G="$B/gen"; rm -rf "$B/o" "$G"; mkdir -p "$B/o" "$G"
# main.c is the G3519 file with five lines changed: the banner; the tick reload and the microsecond count taken from the clock SysConfig set
# (32000 -> CPUCLK_FREQ / 1000, and 32 ticks a microsecond -> CPUCLK_FREQ / 1000000); the start-up call (Device_Init first, as every AM13 example);
# and the console receive interrupt, which SysConfig leaves off on this chip.
sed -e 's/LP-MSPM0G3519, MCAN/LP-AM13E230, MCAN/' -e 's/SysTick_Config(32000U)/SysTick_Config(CPUCLK_FREQ \/ 1000U)/' \
    -e 's/(31999U - v) \/ 32U/(CPUCLK_FREQ \/ 1000U - 1U - v) \/ (CPUCLK_FREQ \/ 1000000U)/' \
    -e 's/^    SYSCFG_DL_init();/    Device_Init();\n    SYSCFG_DL_init();/' -e 's/NVIC_EnableIRQ(UART_0_INST_INT_IRQN);/am13_console_rx_irq_enable();/' "$SHARE/main.c" > "$G/main.c"
"$NODE" "$SYSCFG_PATH/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors \
  --output "$G" "$HERE/board/canopen.syscfg" > "$B/sysconfig.log" 2>&1 || { echo "SysConfig failed: $B/sysconfig.log"; tail -5 "$B/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
INC="-I$SDK/source/compiler/m33_ti_arm_clang -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg -I$SDK/source \
 -I$G -I$SDK/examples/empty/am13e230x_lp"
COMMON="$ARCH $INC -I$HERE/board -I$SHARE -I$CON -I$CON/example -g -std=gnu11 -Wall -Wno-unused-function -Werror=implicit-function-declaration -ffunction-sections -fdata-sections -DCO_USE_GLOBALS"
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
for f in "$G"/ti_sdk_dl_config.c; do cc1 -O2 $COMMON -c "$f" -o "o/$(basename "${f%.c}").o"; done
for f in "$HERE/board/CO_driver.c" "$SHARE/OD.c" "$CON/example/CO_storageBlank.c" "$CON/storage/CO_storage.c" "$CON/CANopen.c" \
         "$CON"/301/CO_ODinterface.c "$CON"/301/CO_NMT_Heartbeat.c "$CON"/301/CO_HBconsumer.c "$CON"/301/CO_Emergency.c "$CON"/301/CO_SDOserver.c \
         "$CON"/301/CO_SDOclient.c "$CON"/301/CO_TIME.c "$CON"/301/CO_SYNC.c "$CON"/301/CO_PDO.c "$CON"/301/CO_fifo.c "$CON"/301/crc16-ccitt.c; do
  cc1 "$OPT" $COMMON -c "$f" -o "o/$(basename "${f%.c}").o"
done
cc1 "$OPT" $COMMON -c "$G/main.c" -o o/main.o
sed -E "s/^--stack_size=.*/--stack_size=$STACK/" "$SDK/ti_sdk_config/am13e230x/default/linker_m33_ti_arm_clang.cmd" > linker.cmd
LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release -llibti_sdk_cfg_default_m33_ti_arm_clang.a -llibarch_ti_sdk_cfg_default_m33_ti_arm_clang.a \
 -llibdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibam13e230x_m33_ti_arm_clang.a"
if [ $ok = 1 ]; then
  "$CLANG" $ARCH o/*.o $LIBS ./linker.cmd -Wl,--rom_model -Wl,--reread_libs -Wl,--diag_suppress=10063 \
    -Wl,--unused_section_elimination=on -Wl,-m,canopen.map "-L$CC/lib" -llibc.a -o canopen.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' canopen.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
FL=$(grep -E '^ +FLASH_BANK0 ' canopen.map | awk '{print $4}'); RS=$(grep -E '^ +RAM_S ' canopen.map | awk '{print $4}'); RC=$(grep -E '^ +RAM_C ' canopen.map | awk '{print $4}')
echo "am13e230 canopennode opt=$OPT flash_used=$((16#$FL)) ram_s_used=$((16#$RS)) ram_c_used=$((16#$RC)) stack_bytes=$STACK" | tee size.txt
"$CC/bin/tiarmsize" canopen.out | tee -a size.txt
echo "built $B/canopen.out"
