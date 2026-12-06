#!/bin/bash
# bash build.sh                       -> out/test/easylogger.out: the test image (console + EasyLogger) for the LP-MSPM0L1306, and out/test/host_ref, the same console on the Mac
# APP=ladder RUNG=name CFX="-DEL_..." bash build.sh   -> out/<name>/easylogger.out: smallest user program with that configuration, for logs/size.txt (see ladder.sh)
# BIGRAM=1 links with 64 kB of RAM so a configuration that does not fit can still be measured (never flashed)
# EasyLogger comes from ../../third-party/easylogger, unedited; the configuration header, the port and the console are ours.
# Never touches a probe or a board.
set -e
cd "$(dirname "$0")"
REPO="$(cd ../.. && pwd)"; tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }   # finds the tools the way frl does; FRL_MSPM0_SDK, FRL_TICLANG, FRL_SYSCONFIG or SDK, TC, SYSCFG override
SDK=${SDK:-$(tp mspm0_sdk --version 2.11.00.07 --path)}
TC=${TC:-$(tp ticlang --version 5.1.1.LTS --path)}
SYSCFG=${SYSCFG:-$(tp sysconfig --version 1.28.0)}
EL=../../third-party/easylogger
APP=${APP:-test}
RUNG=${RUNG:-$APP}
OPT=${OPT:--Os}
STACK=${STACK:-1280}
O=out/$RUNG
# the shipped configuration; a rung of the ladder replaces it with its own CFX
if [ -z "${CFX+x}" ]; then CFX="$(cat shipped.cflags)"; fi
mkdir -p "$O"; rm -f "$O"/*.obj
$SYSCFG --compiler ticlang --product "$SDK/.metadata/product.json" --output "$O" board/l1306.syscfg >"$O"/sysconfig.log 2>&1
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$O"/device_linker.cmd > "$O"/linker.cmd
if [ -n "$BIGRAM" ]; then sed -i '' -E 's/(origin = 0x20000000, length = )0x00001000/\10x00010000/' "$O"/linker.cmd; fi
CC="$TC/bin/tiarmclang"
CF="$OPT -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -gdwarf-3 -ffunction-sections -fdata-sections @$O/device.opt \
 -I$O -Iboard -I$EL/inc -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -DSTACK_BYTES=$STACK $CFX"
SRCS="$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l130x_ticlang.c board/elog_port.c $EL/src/elog.c $EL/src/elog_utils.c $EL/src/elog_buf.c $EL/src/elog_async.c $O/ti_msp_dl_config.c"
if [ "$APP" = test ]; then SRCS="$SRCS board/main.c app/console.c"; else SRCS="$SRCS board/ladder_main.c board/ladder_pump.c"; fi
for f in $SRCS; do
  $CC $CF -c $f -o "$O"/$(basename ${f%.c}).obj 2>>"$O"/compile.log
done
$CC -Wl,-u,_c_int00 "$O"/*.obj -Wl,--unused_section_elimination=on -ldevice.cmd.genlibs -L"$SDK/source" -L"$O" "$O"/linker.cmd \
  -Wl,-m,"$O"/easylogger.map -Wl,--rom_model -Wl,--warn_sections -L"$TC/lib" -llibc.a -o "$O"/easylogger.out 2>&1 | tee "$O"/link.log | head -20
[ -f "$O"/easylogger.out ] && "$TC/bin/tiarmsize" "$O"/easylogger.out | tee "$O"/size.txt
# the Mac reference: the same console, the same EasyLogger sources and configuration header, a port that prints to stdout
if [ "$APP" = test ]; then
  cc -O1 -Wall -Wno-format-security -Wno-unused-but-set-variable -Wno-implicit-function-declaration -DHOST_BUILD -Iboard -I$EL/inc $CFX \
     host/mac_port.c app/console.c $EL/src/elog.c $EL/src/elog_utils.c $EL/src/elog_buf.c $EL/src/elog_async.c -o "$O"/host_ref
fi
exit 0
