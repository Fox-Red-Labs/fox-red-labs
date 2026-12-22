#!/bin/bash
# Unity on the LP-MSPM0C1104. Build only: never touches a probe or a board.
#   OUT=<scratch folder> [SUITE=min] [RUNG=default] [GEN_ARGS="--first 0 --count 40"] [OPT=-Os] bash build.sh
# SUITE is a file in tests/ without .c. RUNG names a row of the size ladder (see logs/size.txt) and is the
# list of Unity -D options below. Output: $OUT/$SUITE-$RUNG/unity.out and a line of sizes.
# UNITY=<checkout> builds against another Unity tree (default third-party/unity); UPSTREAM_RUNNER=1 uses upstream's generate_test_runner.rb (stack table) instead of host/gen_runner.py.
# The stack is sized to fill the RAM that the program leaves free: a first link measures the static data, a second
# link gives the rest of the 1,024 bytes to the stack.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"; tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }   # finds the tools the way frl does; FRL_MSPM0_SDK, FRL_TICLANG, FRL_SYSCONFIG or SDK, TC, SYSCFG override
SDK=${SDK:-$(tp mspm0_sdk --version 2.11.00.07 --path)}
TC=${TC:-$(tp ticlang --version 5.1.1.LTS --path)}
SYSCFG=${SYSCFG:-$(tp sysconfig --version 1.28.0)}
UNITY=${UNITY:-$HERE/../../third-party/unity}
OUT=${OUT:?set OUT to a scratch folder}
SUITE=${SUITE:-min}
SUITE_DIR=${SUITE_DIR:-$HERE/tests}
RUNG=${RUNG:-default}
OPT=${OPT:--Os}
RAM=1024
# BOARD=g3507: the same Cortex-M0+ build on the LP-MSPM0G3507 (32 kB RAM). The stack keeps the C1104's size (STACK, default 872 bytes) and sits
# directly above GUARD bytes (default 1,536) of painted RAM, so a stack that outgrows 872 bytes lands in the guard, never in live data.
BOARD=${BOARD:-c1104}
if [ "$BOARD" = g3507 ]; then BSYS=g3507; STARTUP=startup_mspm0g350x_ticlang.c; GUARD=${GUARD:-1536}; GSTACK=${STACK:-872}; GEXTRA="-DFRL_GUARD -DGUARD_BYTES=$GUARD"
else BSYS=c1104; STARTUP=startup_mspm0c110x_ticlang.c; GEXTRA=""; fi
D=$(bash "$HERE/rungs.sh" "$RUNG")
W=$OUT/${NAME:-$SUITE-$RUNG}; mkdir -p $W/gen; cd $W
# SysConfig output depends only on board/c1104.syscfg: made once per scratch folder, then copied
if [ ! -f $OUT/_gen-$BSYS/ti_msp_dl_config.c ]; then
  mkdir -p $OUT/_gen-$BSYS
  $SYSCFG --compiler ticlang --product "$SDK/.metadata/product.json" --output $OUT/_gen-$BSYS $HERE/board/$BSYS.syscfg >$OUT/_gen-$BSYS.log 2>&1
fi
cp $OUT/_gen-$BSYS/* gen/
# runner, from tests/ so Unity prints a relative file name
if [ -n "$UPSTREAM_RUNNER" ]; then ( cd $SUITE_DIR && ruby $UNITY/auto/generate_test_runner.rb $SUITE.c $W/runner.c ) >runner.log 2>&1
else ( cd $SUITE_DIR && python3 $HERE/host/gen_runner.py $SUITE.c $W/runner.c --defs="$D" $GEN_ARGS ) 2>runner.log; fi
CC="$TC/bin/tiarmclang"
link_with_stack() {
  local STACK=$1
  sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" gen/device_linker.cmd > linker.cmd
  if [ "$BOARD" = g3507 ]; then   # SRAM = data | GUARD | STK; the stack section fills STK exactly, the guard is the RAM below it
    python3 - "$STACK" "$GUARD" <<'PYEOF'
import re, sys
stack, guard = int(sys.argv[1]), int(sys.argv[2]); t = open("linker.cmd").read()
m = re.search(r"SRAM\s+\(RWX\)\s*:\s*origin = (0x[0-9A-Fa-f]+), length = (0x[0-9A-Fa-f]+)", t)
o, n = int(m.group(1), 16), int(m.group(2), 16); top = o + n; stk = top - stack; g = stk - guard
t = t.replace(m.group(0), f"SRAM            (RWX) : origin = 0x{o:08X}, length = 0x{g - o:X}\n    GUARD           (RW)  : origin = 0x{g:08X}, length = 0x{guard:X}\n    STK             (RWX) : origin = 0x{stk:08X}, length = 0x{stack:X}")
t = t.replace(".stack  :   > SRAM (HIGH)", ".stack  :   > STK").replace("SECTIONS\n{", f"__GUARD_LO = 0x{g:08X};\n\nSECTIONS\n{{", 1)
open("linker.cmd", "w").write(t)
PYEOF
  fi
  # BIGFLASH=1 pretends the flash is 256 kB so an oversize rung can still be measured; that image is never flashed
  if [ -n "$BIGFLASH" ]; then sed -i.bak -E "s/(FLASH +\(RX\) +: origin = 0x00000000, length = )0x00004000/\10x00040000/" linker.cmd; rm -f linker.cmd.bak; fi
  CF="$OPT -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -gdwarf-3 -ffunction-sections -fdata-sections @gen/device.opt \
   -Igen -I$HERE/board -I$SUITE_DIR -I$UNITY/test/tests -I$UNITY/src -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source \
   -DUNITY_INCLUDE_CONFIG_H -DFRL_BOARD -DSTACK_BYTES=$STACK $GEXTRA $D $EXTRA"
  rm -f *.obj unity.out
  for f in $SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$STARTUP $HERE/board/board.c \
           $UNITY/src/unity.c $SUITE_DIR/$SUITE.c runner.c gen/ti_msp_dl_config.c; do
    $CC $CF -c $f -o $(basename ${f%.c}).obj 2>>build.log
  done
  $CC -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wl,-u,_c_int00 *.obj -Wl,--unused_section_elimination=on \
    -ldevice.cmd.genlibs -L"$SDK/source" -Lgen linker.cmd -Wl,-m,unity.map -Wl,--rom_model -Wl,--warn_sections -L"$TC/lib" -llibc.a -o unity.out 2>>link.log
}
: > build.log; : > link.log
if [ "$BOARD" = g3507 ]; then STATIC=0; STACK=$GSTACK; else
link_with_stack 64
STATIC=$(python3 $HERE/host/map_sizes.py unity.map --static)
STACK=$(( (RAM - STATIC) / 8 * 8 ))
fi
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
