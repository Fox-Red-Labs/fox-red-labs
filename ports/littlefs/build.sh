#!/bin/bash
# One command: bash build.sh [demo|powerloss]     (default demo)
#   demo       the demo image: boot counter, log, directory listing, timings
#   powerloss  the test image: same boot steps, then a write loop for the Mac's reset test
#   format     the test image that formats the file system on every boot: flash it and run it once for a clean start
# littlefs comes from third-party/littlefs (v2.11.3, unmodified). SDK and TC default to TI's install folders on macOS.
set -e
cd "$(dirname "$0")"
SDK=${SDK:-${FRL_MSPM0_SDK:-/Applications/ti/mspm0_sdk_2_11_00_07}}
TC=${TC:-${FRL_TICLANG:-/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS}}
OPT=${OPT:--Os}
MODE=${1:-demo}
LFS=../../third-party/littlefs
CC="$TC/bin/tiarmclang"
O=out/$MODE; mkdir -p $O
DEFS="-D__MSPM0G3519__ -DLFS_NO_MALLOC -DLFS_NO_ASSERT -DLFS_NO_DEBUG -DLFS_NO_WARN -DLFS_NO_ERROR"
case $MODE in powerloss) DEFS="$DEFS -DPOWERLOSS" ;; format) DEFS="$DEFS -DPOWERLOSS -DFORCE_FORMAT" ;; esac
# Size of littlefs alone: compile its two files with the same flags and read the object sizes.
CF="$OPT -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -ffunction-sections -fdata-sections $DEFS -I$LFS -I app -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source"
for f in $LFS/lfs.c $LFS/lfs_util.c; do $CC $CF -c $f -o $O/$(basename $f .c).o; done
$CC $CF -c app/main.c -o $O/main.o; $CC $CF -c app/lfs_flash.c -o $O/lfs_flash.o; $CC $CF -c app/hal.c -o $O/hal.o
$CC $CF -c $SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g351x_ticlang.c -o $O/startup.o
$CC -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb $O/*.o -o $O/littlefs-$MODE.out \
  -L"$SDK/source/ti/devices/msp/m0p/linker_files/ticlang" -Wl,-lmspm0g3519.cmd \
  -Wl,--stack_size=2048 -Wl,-m,$O/littlefs-$MODE.map -Wl,--rom_model -L"$TC/lib" -llibc.a \
  "$SDK/source/ti/driverlib/lib/ticlang/m0p/mspm0gx51x/driverlib.a"
echo "== whole image"; "$TC/bin/tiarmsize" $O/littlefs-$MODE.out
echo "== littlefs only (lfs.o + lfs_util.o)"; "$TC/bin/tiarmsize" $O/lfs.o $O/lfs_util.o
echo "== block device (lfs_flash.o)"; "$TC/bin/tiarmsize" $O/lfs_flash.o
