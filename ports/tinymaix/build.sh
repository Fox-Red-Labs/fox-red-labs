#!/bin/bash
# bash build.sh            -> out/tinymaix.out (LP-MSPM0L1306, MNIST int8, plain C backend) and out/host_ref (the same source built for the Mac)
# CFX=-DTM_DEFAULT_SCRATCH OUT=out-default bash build.sh   -> upstream's default scratch sizes (does not fit: kept for the numbers)
# TinyMaix comes from ../../third-party/tinymaix, unedited; only the port header board/tm_port.h and an 8-byte aligned copy of the model are ours.
# Never touches a probe or a board.
set -e
cd "$(dirname "$0")"
REPO="$(cd ../.. && pwd)"; tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }   # finds the tools the way frl does; FRL_MSPM0_SDK, FRL_TICLANG, FRL_SYSCONFIG or SDK, TC, SYSCFG override
SDK=${SDK:-$(tp mspm0_sdk --version 2.11.00.07 --path)}
TC=${TC:-$(tp ticlang --version 5.1.1.LTS --path)}
SYSCFG=${SYSCFG:-$(tp sysconfig --version 1.28.0)}
TM=../../third-party/tinymaix
OPT=${OPT:--Os}
STACK=${STACK:-1024}
OUT=${OUT:-out}
G=gen
mkdir -p "$OUT" $G
rm -f "${OUT:?}"/*.obj
# The model file declares "const uint8_t mdl_data[N]" with no alignment; TinyMaix reads 32-bit and float fields from it through
# struct pointers, which a Cortex-M0+ faults on at an odd address. Same bytes, aligned to 8.
sed 's/^const uint8_t mdl_data\[/const uint8_t __attribute__((aligned(8))) mdl_data[/' $TM/tools/tmdl/mnist_valid_q.h > $G/mnist_valid_q.h
grep -q 'aligned(8))) mdl_data' $G/mnist_valid_q.h
# A quoted #include "tm_port.h" finds the file next to tinymaix.h first, so a port header on -I would lose. Use a copy of tinymaix.h
# (byte for byte) beside board/tm_port.h and leave upstream's include/ off the path.
mkdir -p $G/tm_inc; cp $TM/include/tinymaix.h $G/tm_inc/; cp board/tm_port.h $G/tm_inc/
$SYSCFG --compiler ticlang --product "$SDK/.metadata/product.json" --output "$OUT" board/l1306.syscfg >"$OUT"/sysconfig.log 2>&1
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$OUT"/device_linker.cmd > "$OUT"/linker.cmd
CC="$TC/bin/tiarmclang"
CF="$OPT -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -gdwarf-3 -ffunction-sections -fdata-sections @$OUT/device.opt \
 -I$OUT -I$G -I$G/tm_inc -I$TM/src -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -DSTACK_BYTES=$STACK $CFX"
for f in $SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l130x_ticlang.c board/main.c $TM/src/tm_model.c $TM/src/tm_layers.c "$OUT"/ti_msp_dl_config.c; do
  $CC $CF -c $f -o "$OUT"/$(basename ${f%.c}).obj
done
$CC -Wl,-u,_c_int00 "$OUT"/*.obj -Wl,--unused_section_elimination=on -ldevice.cmd.genlibs -L"$SDK/source" -L"$OUT" "$OUT"/linker.cmd \
  -Wl,-m,"$OUT"/tinymaix.map -Wl,--rom_model -Wl,--warn_sections -L"$TC/lib" -llibc.a -o "$OUT"/tinymaix.out 2>&1 | tee "$OUT"/link.log | head -20
[ -f "$OUT"/tinymaix.out ] && "$TC/bin/tiarmsize" "$OUT"/tinymaix.out | tee "$OUT"/size.txt
# the Mac reference: same sources, same tm_port.h, no fused multiply-add so float results match the board's soft-float bit for bit
if [ "$OUT" = out ]; then
  cc -O1 -ffp-contract=off -DHOST_BUILD -I$G -I$G/tm_inc -I$TM/src host/ref_main.c $TM/src/tm_model.c $TM/src/tm_layers.c -lm -o "$OUT"/host_ref
fi
exit 0
