#!/bin/bash
# LP-EM-CC2755P10 image of the nanopb test program -> out/cc2755p10/nanopb.out and nanopb.hex.   BUILD ONLY: never touches a probe or a board.
#   bash boards/cc2755p10/build.sh            (from ports/nanopb or anywhere)
# nanopb comes from third-party/nanopb, unedited. The generated C is the same sensor.pb.c/.h the LP-MSPM0L1306 build uses (gen/l1306, same proto).
# Tools are found as frl finds them; FRL_F3_SDK, FRL_TICLANG, FRL_SYSCONFIG or SDK, TC, SYSCFG override. STACK sets the stack in bytes (default 1024), OPT the optimisation (default -Oz as in TI makefiles), HEAP the heap in bytes (default 0: no malloc is linked; the SDK file says 8192).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; PORT="$(cd "$HERE/../.." && pwd)"; REPO="$(cd "$PORT/../.." && pwd)"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
SDK=${SDK:-$(tp f3_sdk --path)}
TC=${TC:-$(tp ticlang --version 5.1.1.LTS --path)}
SYSCFG=${SYSCFG:-$(tp sysconfig --version 1.26.3 2>/dev/null || tp sysconfig)}
STACK=${STACK:-1024}; OPT=${OPT:--Oz}
NP=$REPO/third-party/nanopb; G=$PORT/gen/l1306
O=${OUT:-$PORT/out/cc2755p10}; mkdir -p "$O"; rm -f "$O"/*.obj
cd "$O"
$SYSCFG --compiler ticlang --product "$SDK/.metadata/product.json" --output . "$HERE/cc2755p10.syscfg" > sysconfig.log 2>&1
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/; s/^--heap_size=[0-9]+/--heap_size=${HEAP:-0}/" "$HERE/lpf3_nortos.cmd" > linker.cmd
CC="$TC/bin/tiarmclang"
CF="$OPT -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -Wall -gdwarf-3 -ffunction-sections -fdata-sections @ti_utils_build_compiler.opt \
 -I. -I$G -I$NP -I$SDK/source -I$SDK/kernel/nortos -I$SDK/kernel/nortos/posix \
 -I$SDK/tfm_s/build/cc27xxx10/production_full/Release/export/tfm/inc -I$SDK/source/third_party/tfm/config -I$SDK/source/third_party/tfm/interface/include \
 -I$SDK/source/third_party/tfm/secure_fw/include -I$SDK/source/third_party/psa_crypto/include -I$SDK/source/third_party/mbedtls/include \
 -I$SDK/source/third_party/mbedtls/ti -I$SDK/source/third_party/mbedtls/ti/port \
 -DMBEDTLS_CONFIG_FILE=<configs/config-hsm.h> -DMBEDTLS_PSA_CRYPTO_CONFIG_FILE=<configs/config-psa-crypto-hsm.h> -DSTACK_BYTES=$STACK"
for f in "$HERE/main.c" "$G/sensor.pb.c" "$NP/pb_common.c" "$NP/pb_encode.c" "$NP/pb_decode.c" ti_drivers_config.c ti_devices_config.c; do
  $CC $CF -c "$f" -o "$(basename "${f%.c}").obj"
done
$CC -Wl,-u,_c_int00 *.obj -L"$SDK/source" -L"$SDK/tfm_s" -L"$SDK/kernel/nortos" ti_utils_build_linker.cmd.genlibs linker.cmd \
  -Wl,-m,nanopb.map -Wl,--rom_model -Wl,--warn_sections -L"$TC/lib" -llibc.a -o nanopb.out
"$SDK/tools/common/crc_tool/crc_tool" patch-image --elf ./nanopb.out --symbol-prefix ti_utils_build_GenMap_sym_CRC --output ./nanopb.out
"$TC/bin/tiarmobjcopy" -O ihex nanopb.out nanopb.hex
"$TC/bin/tiarmsize" nanopb.out | tee size.txt
