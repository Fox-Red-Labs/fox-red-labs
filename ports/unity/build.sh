#!/bin/bash
# Unity on the LP-MSPM0C1104. Build only: never touches a probe or a board.
#   OUT=<scratch folder> [SUITE=min] [RUNG=default] [GEN_ARGS="--first 0 --count 40"] [OPT=-Os] bash build.sh
# SUITE is a file in tests/ without .c. RUNG names a row of the size ladder (see logs/size.txt) and is the
# list of Unity -D options below. Output: $OUT/$SUITE-$RUNG/unity.out and a line of sizes.
# The stack is sized to fill the RAM that the program leaves free: a first link measures the static data, a second
# link gives the rest of the 1,024 bytes to the stack.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"; tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }   # finds the tools the way frl does; FRL_MSPM0_SDK, FRL_TICLANG, FRL_SYSCONFIG or SDK, TC, SYSCFG override
SDK=${SDK:-$(tp mspm0_sdk --version 2.11.00.07 --path)}
TC=${TC:-$(tp ticlang --version 5.1.1.LTS --path)}
SYSCFG=${SYSCFG:-$(tp sysconfig --version 1.28.0)}
UNITY=$HERE/../../third-party/unity
OUT=${OUT:?set OUT to a scratch folder}
SUITE=${SUITE:-min}
SUITE_DIR=${SUITE_DIR:-$HERE/tests}
RUNG=${RUNG:-default}
OPT=${OPT:--Os}
RAM=1024
D=$(bash "$HERE/rungs.sh" "$RUNG")
W=$OUT/${NAME:-$SUITE-$RUNG}; mkdir -p $W/gen; cd $W
# SysConfig output depends only on board/c1104.syscfg: made once per scratch folder, then copied
if [ ! -f $OUT/_gen/ti_msp_dl_config.c ]; then
  mkdir -p $OUT/_gen
  $SYSCFG --compiler ticlang --product "$SDK/.metadata/product.json" --output $OUT/_gen $HERE/board/c1104.syscfg >$OUT/_gen.log 2>&1
fi
cp $OUT/_gen/* gen/
# runner, from tests/ so Unity prints a relative file name
( cd $SUITE_DIR && python3 $HERE/host/gen_runner.py $SUITE.c $W/runner.c --defs="$D" $GEN_ARGS ) 2>runner.log
CC="$TC/bin/tiarmclang"
link_with_stack() {
  local STACK=$1
  sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" gen/device_linker.cmd > linker.cmd
  # BIGFLASH=1 pretends the flash is 256 kB so an oversize rung can still be measured; that image is never flashed
  if [ -n "$BIGFLASH" ]; then sed -i.bak -E "s/(FLASH +\(RX\) +: origin = 0x00000000, length = )0x00004000/\10x00040000/" linker.cmd; rm -f linker.cmd.bak; fi
  CF="$OPT -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -gdwarf-3 -ffunction-sections -fdata-sections @gen/device.opt \
   -Igen -I$HERE/board -I$SUITE_DIR -I$UNITY/test/tests -I$UNITY/src -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source \
   -DUNITY_INCLUDE_CONFIG_H -DFRL_BOARD -DSTACK_BYTES=$STACK $D $EXTRA"
  rm -f *.obj unity.out
  for f in $SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0c110x_ticlang.c $HERE/board/board.c \
           $UNITY/src/unity.c $SUITE_DIR/$SUITE.c runner.c gen/ti_msp_dl_config.c; do
    $CC $CF -c $f -o $(basename ${f%.c}).obj 2>>build.log
  done
  $CC -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wl,-u,_c_int00 *.obj -Wl,--unused_section_elimination=on \
    -ldevice.cmd.genlibs -L"$SDK/source" -Lgen linker.cmd -Wl,-m,unity.map -Wl,--rom_model -Wl,--warn_sections -L"$TC/lib" -llibc.a -o unity.out 2>>link.log
}
: > build.log; : > link.log
link_with_stack 64
STATIC=$(python3 $HERE/host/map_sizes.py unity.map --static)
STACK=$(( (RAM - STATIC) / 8 * 8 ))
# alignment of the last RAM section can leave the full-size stack 8 bytes too large: take 8 bytes off and link again
for try in 1 2 3 4 5 6; do
  : > link.log
  if link_with_stack $STACK; then break; fi
  STACK=$((STACK - 8))
done
[ -f unity.out ] && [ -s unity.out ] || exit 1
echo "stack=$STACK static=$STATIC" > stack.txt
"$TC/bin/tiarmsize" unity.out | tee size.txt
python3 $HERE/host/map_sizes.py unity.map --suite $SUITE | tee -a size.txt
