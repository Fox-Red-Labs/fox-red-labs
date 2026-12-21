#!/bin/bash
# Build the ML-KEM-768 and ML-DSA-44 timing image for the LP-MSPM33C321A. BUILD ONLY: never touches a probe or a board.
#   ./build_pqc.sh [O3|Os|O2] [mhz]     (default O3, 160)  ->  $PQC_OUT/pqc-<opt>-<mhz>/bench.out, bench.map, build-id.txt
# mlkem-native and mldsa-native are used unmodified from third-party/; the shared harness is portability/pqc-join/core.
# The stack is 64 kB (ML-DSA-44 signing needs 51 kB). 160 MHz is the clock of the key-exchange rows; the AES row ran at 32 MHz.
set -e
OPT=${1:-O3}; MHZ=${2:-160}
. "$(dirname "$0")/common.sh"
O="${PQC_OUT:-$PWD/out}/pqc-$OPT-$MHZ"; G="$O/gen"; rm -rf "$O"; mkdir -p "$O"
STACK=65536 gen "$G" "$MHZ" || exit 1
cd "$O"
CLANG=$CC/bin/tiarmclang
ARCH="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16"
PJ="$REPO/portability/pqc-join/core"; ML="$REPO/third-party/mlkem-native/mlkem"; MD="$REPO/third-party/mldsa-native/mldsa"
BID="mspm33c321a-pqc-$OPT-$MHZ-$(date +%Y%m%d%H%M%S)"
CF="-$OPT $ARCH @$G/device.opt -I$G -I$HERE -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall -DCPU_HZ=${MHZ}000000u"
MLF="-DMLK_CONFIG_PARAMETER_SET=768 -DMLK_CONFIG_NO_RANDOMIZED_API -I$ML -I$PJ"
MDF="-DMLD_CONFIG_PARAMETER_SET=44 -DMLD_CONFIG_NO_RANDOMIZED_API -I$MD -I$PJ"
c() { "$CLANG" $CF "$@"; }
SU="$SDK/source/ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c"
c -DPQC_BUILD_ID="\"$BID\"" -DPQC_OPT="\"-$OPT\"" -I"$PJ" -I"$MD" $MLF -c "$HERE/pqc_main.c" -o main.o
c -c "$G/ti_msp_dl_config.c" -o ti_msp_dl_config.o
c -c "$SU" -o startup.o
c $MLF -c "$ML/mlkem_native.c" -o mlkem_native.o
c $MLF -c "$PJ/pqc_join.c" -o pqc_join.o
c -c "$PJ/pqc_sym.c" -o pqc_sym.o
c $MDF -c "$MD/mldsa_native.c" -o mldsa_native.o
c $MDF -c "$PJ/pqc_sign.c" -o pqc_sign.o
"$CLANG" $ARCH -Wl,-u,_c_int00 ./*.o -l"$G/device.cmd.genlibs" "-L$SDK/source" "$G/device_linker.cmd" -Wl,-m,bench.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o bench.out
grep -E '^ +(BCR|BSL)_CONFIG ' bench.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || true
echo "$BID" > build-id.txt
grep -E '^ +(FLASH|SRAM) ' bench.map   # the 'used' column is the 4th number
echo "built $O/bench.out ($BID)"
