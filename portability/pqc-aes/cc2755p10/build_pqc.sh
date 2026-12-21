#!/bin/bash
# Build the ML-KEM-768 and ML-DSA-44 timing image for the LP-EM-CC2755P10. BUILD ONLY: never touches a probe or a board.
#   ./build_pqc.sh [-O3|-Os|-O2]     (default -O3)  ->  out/pqc<opt>/image.out, image.hex, image.map, build-id.txt, ccfg.txt
# mlkem-native and mldsa-native are used unmodified from third-party/. The harness code that is the same on every board is
# portability/pqc-join/core. Tools are found the way frl finds them (F3 SDK, SysConfig, TI Arm Clang 5.1.1.LTS); set
# FRL_F3_SDK, FRL_SYSCONFIG or FRL_TICLANG to choose. STACK=<bytes> sets the stack (default 65536). Output goes to $PQC_OUT or ./out.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; TP="$REPO/tools/frl/toolpath.py"
OPT="${1:--O3}"; NAME="pqc${OPT}"; OUT="${PQC_OUT:-$PWD/out}"; B="$OUT/$NAME"
SDK="$(python3 "$TP" f3_sdk --path)" || exit 2
SYSCFG_TOOL="$(python3 "$TP" sysconfig)" || exit 2
CGT="$(python3 "$TP" ticlang --path)" || exit 2
CLANG="$CGT/bin/tiarmclang"
TFM_INC="-I$SDK/tfm_s/build/cc27xxx10/production_full/Release/export/tfm/inc -I$SDK/source/third_party/tfm/interface/include"
ARCH="-mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 $TFM_INC -Wl,--search_path=$SDK/tfm_s"
rm -rf "$B"; mkdir -p "$B/gen"; G="$B/gen"
"$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/pqc.syscfg" > "$B/syscfg.log" 2>&1 || { echo "SysConfig failed: $B/syscfg.log"; tail -5 "$B/syscfg.log"; exit 1; }
PJ="$REPO/portability/pqc-join/core"; ML="$REPO/third-party/mlkem-native/mlkem"; MD="$REPO/third-party/mldsa-native/mldsa"
BID="cc2755p10-$NAME-$(date +%Y%m%d%H%M%S)"
COMMON=(-mthumb $ARCH "@$G/ti_utils_build_compiler.opt" -I"$G" -I"$HERE/../common" "-I$SDK/source" "-I$SDK/kernel/nortos" "-I$SDK/kernel/nortos/posix" -gdwarf-3 -Wall)
MLF=(-DMLK_CONFIG_PARAMETER_SET=768 -DMLK_CONFIG_NO_RANDOMIZED_API -I"$ML" -I"$PJ")
MDF=(-DMLD_CONFIG_PARAMETER_SET=44 -DMLD_CONFIG_NO_RANDOMIZED_API -I"$MD" -I"$PJ")
: > "$B/build.log"; ok=1
cc1() { echo "$CLANG $*" >> "$B/build.log"; "$CLANG" "$@" >> "$B/build.log" 2>&1 || ok=0; }
for f in "$HERE/main_nortos.c" "$G"/ti_*.c; do [ -f "$f" ] && cc1 -O2 "${COMMON[@]}" -c "$f" -o "$B/$(basename "${f%.c}").o"; done
cc1 -O2 "${COMMON[@]}" "${MLF[@]}" -I"$MD" -DPQC_BUILD_ID="\"$BID\"" -DPQC_OPT="\"$OPT\"" -c "$HERE/pqc_board.c" -o "$B/pqc_board.o"
cc1 "$OPT" "${COMMON[@]}" "${MLF[@]}" -c "$ML/mlkem_native.c" -o "$B/mlkem_native.o"
cc1 "$OPT" "${COMMON[@]}" "${MLF[@]}" -c "$PJ/pqc_join.c" -o "$B/pqc_join.o"
cc1 "$OPT" "${COMMON[@]}" -c "$PJ/pqc_sym.c" -o "$B/pqc_sym.o"
cc1 "$OPT" "${COMMON[@]}" "${MDF[@]}" -c "$MD/mldsa_native.c" -o "$B/mldsa_native.o"
cc1 "$OPT" "${COMMON[@]}" "${MDF[@]}" -c "$PJ/pqc_sign.c" -o "$B/pqc_sign.o"
if [ $ok = 1 ]; then
	sed -E "s/^--stack_size=[0-9]+/--stack_size=${STACK:-65536}/; s/^--heap_size=[0-9]+/--heap_size=0/" "$HERE/lpf3_nortos.cmd" > "$B/linker.cmd"
	( cd "$B" && "$CLANG" $ARCH -Wl,-u,_c_int00 ./*.o "-L$SDK/source" "-L$SDK/kernel/nortos" "-Wl,--search_path=$G" \
		"$G/ti_utils_build_linker.cmd.genlibs" ./linker.cmd "-Wl,-m,image.map" -Wl,--rom_model -Wl,--warn_sections "-L$CGT/lib" -llibc.a -o image.out ) >> "$B/build.log" 2>&1 || ok=0
fi
[ $ok = 1 ] && { "$SDK/tools/common/crc_tool/crc_tool" patch-image --elf "$B/image.out" --symbol-prefix ti_utils_build_GenMap_sym_CRC --output "$B/image.out" >> "$B/build.log" 2>&1 || ok=0; }
[ $ok = 1 ] && { "$CGT/bin/tiarmobjcopy" -O ihex "$B/image.out" "$B/image.hex" >> "$B/build.log" 2>&1 || ok=0; }
if [ $ok = 0 ]; then echo "BUILD FAILED (see $B/build.log)"; grep -iE "error|undefined" "$B/build.log" | head -15; exit 1; fi
# Refuse an image whose CCFG could lock the chip: the permission fields that keep the debugger and erase working must stay ALLOW.
for p in allowDebugPort allowEnergyTrace allowFlashVerify allowFlashProgram allowChipErase allowToolsClientMode allowReturnToFactory; do
	grep -qE "\.$p[[:space:]]*=[[:space:]]*CCFG_PERMISSION_ALLOW" "$G/ti_devices_config.c" || { echo "CCFG CHECK FAILED: $p is not CCFG_PERMISSION_ALLOW"; exit 1; }
done
echo "cc23 CCFG: allowDebugPort allowEnergyTrace allowFlashVerify allowFlashProgram allowChipErase allowToolsClientMode allowReturnToFactory = CCFG_PERMISSION_ALLOW" > "$B/ccfg.txt"
echo "$BID" > "$B/build-id.txt"
mkdir -p "$B/objs"; mv "$B"/*.o "$B/objs/" 2>/dev/null
python3 - "$B/image.map" <<'PY'
import re, sys
m = open(sys.argv[1]).read()
for n in ("FLASH", "SRAM"):
    r = re.search(r"^\s+%s\s+\w+\s+\w+\s+(\w+)" % n, m, re.M); print("%s used: %d B" % (n, int(r.group(1), 16)))
PY
echo "built $B/image.out ($BID)"
