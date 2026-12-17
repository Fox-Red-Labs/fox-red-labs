#!/bin/bash
# bash build.sh                  -> out/test/threadx.out: the test image (console, three workers, mutex, queue, semaphore, event flags) for the LP-MSPM0L1306
# APP=min bash build.sh          -> out/min/threadx.out: ThreadX with one thread that sleeps, nothing else ("kernel alone")
# TRIM=1                         -> kernel built with error checking, stack filling and redundant clearing off (tx_user.h); output in out/<app>-trim
# SYSTICK=1                     -> the benchmarks read SysTick instead of TIMG0 (a second clock for the same measurement); out/test-systick
# RUNG=name EXTRA="-D..."       -> a size-ladder rung: extra compiler defines, output in out/<app>-<name> (BIGRAM=1 links against 64 kB of RAM so a build that does not fit can still be measured; never flashed)
# STACK=n                        -> interrupt (main) stack in bytes, default 256
# OPT=-Os                        -> compiler optimisation, default -O2
# ThreadX comes from ../../third-party/threadx (cortex_m0/gnu port), unedited. Never touches a probe or a board.
set -e
cd "$(dirname "$0")"
REPO="$(cd ../.. && pwd)"; tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
SDK=${SDK:-$(tp mspm0_sdk --version 2.11.00.07 --path)}
TC=${TC:-$(tp ticlang --version 5.1.1.LTS --path)}
SYSCFG=${SYSCFG:-$(tp sysconfig --version 1.28.0)}
TX=../../third-party/threadx
APP=${APP:-test}
STACK=${STACK:-256}
OPT=${OPT:--O2}
NAME=$APP; [ -n "$RUNG" ] && NAME=$APP-$RUNG; [ -n "$SYSTICK" ] && NAME=$APP-systick; [ -n "$TRIM" ] && NAME=$APP-trim; [ -n "$OPT_TAG" ] && NAME=$NAME-$OPT_TAG
O=out/$NAME
if [ "$APP" = test ]; then SC=board/l1306.syscfg; else SC=board/min.syscfg; fi
mkdir -p "$O"; rm -f "$O"/*.obj "$O"/*.o "$O"/compile.log
$SYSCFG --compiler ticlang --product "$SDK/.metadata/product.json" --output "$O" $SC >"$O"/sysconfig.log 2>&1
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$O"/device_linker.cmd > "$O"/linker.cmd
[ -n "$BIGRAM" ] && sed -i "" -E "s/(origin = 0x20000000, length = )0x00001000/\10x00010000/" "$O"/linker.cmd
CC="$TC/bin/tiarmclang"
DEFS="-DTX_INCLUDE_USER_DEFINE_FILE -DSTACK_BYTES=$STACK $EXTRA"
[ "$APP" = test ] && [ -z "$TRIM" ] && DEFS="$DEFS -DTX_PERF"
[ -n "$TRIM" ] && DEFS="$DEFS -DTX_TRIM"
[ -n "$SYSTICK" ] && DEFS="$DEFS -DSYSTICK_CLOCK"
CF="$OPT -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -gdwarf-3 -ffunction-sections -fdata-sections @$O/device.opt \
 -I$O -Iboard -I$TX/common/inc -I$TX/ports/cortex_m0/gnu/inc -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source $DEFS"
# kernel sources into a library, so only the services the program calls are linked
for f in $TX/common/src/*.c; do $CC $CF -c $f -o "$O"/$(basename ${f%.c}).o 2>>"$O"/compile.log; done
for f in $TX/ports/cortex_m0/gnu/src/*.S board/tx_initialize_low_level.S; do $CC $CF -c $f -o "$O"/$(basename ${f%.S}).o 2>>"$O"/compile.log; done
rm -f "$O"/libtx.a; "$TC/bin/tiarmar" rc "$O"/libtx.a "$O"/tx*.o; rm -f "$O"/tx*.o
SRCS="$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l130x_ticlang.c board/$([ "$APP" = test ] && echo main || echo min).c $O/ti_msp_dl_config.c"
for f in $SRCS; do $CC $CF -c $f -o "$O"/$(basename ${f%.c}).obj 2>>"$O"/compile.log || { tail -20 "$O"/compile.log; exit 1; }; done
$CC -Wl,-u,_c_int00 "$O"/*.obj "$O"/libtx.a -Wl,--unused_section_elimination=on -ldevice.cmd.genlibs -L"$SDK/source" -L"$O" "$O"/linker.cmd \
  -Wl,-m,"$O"/threadx.map -Wl,--rom_model -Wl,--warn_sections -L"$TC/lib" -llibc.a -o "$O"/threadx.out 2>&1 | tee "$O"/link.log | head -20
[ -f "$O"/threadx.out ] && "$TC/bin/tiarmsize" "$O"/threadx.out | tee "$O"/size.txt
grep -c "warning\|error" "$O"/compile.log || true
exit 0
