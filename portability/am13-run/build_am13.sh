#!/bin/bash
# Build a comparison program for the LP-AM13E230 (Cortex-M33, 200 MHz). BUILD ONLY: never touches a probe or a board.
# Written 2026-12-20. Its coremark-O3, fft-O3 and occ -O3 images RAN on the board that day; the aes image and the occ -Os images have not been run.
#   build_am13.sh coremark [O3 O2 Os Oz]     bare-metal CoreMark, the unmodified EEMBC files (third-party/coremark) and the lab's port
#   build_am13.sh fft [O3]                   the shared 256-point FFT test (portability/fft/tb_fft.c) on the SDK's prebuilt CMSIS-DSP
#   build_am13.sh aes [O2]                   hardware AES (DriverLib) against tiny-AES-c, AES-256 ECB, and the CRC unit (am13e230/bench/crypto/main.c)
#   build_am13.sh occ [model ...]            room-occupancy models in plain C at -O3 and -Os (am13e230/bench/occupancy/main.c); the NPU and NNC
#                                            images are NOT built here (TI's NNC compiler is not shipped)
# Called by portability/coremark/build_coremark.sh am13e230, portability/fft/build_fft.sh am13e230, portability/pqc-aes/build_aes.sh am13e230
# and portability/ai-inference/build_occ.sh am13e230.
# What it uses, the way the lab's am13e230/prebuild.sh and tools/build_tb.sh did, with the tools found the way frl finds them
# (TI's install folders, or FRL_AM13_SDK, FRL_SYSCONFIG, FRL_TICLANG):
#   AM13E2x SDK 26.01.00.03.STS, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0.
#   Clock and drivers: SysConfig output of the SDK's own examples/benchmarks/coremark example.syscfg (TI's 200 MHz clock), unedited.
#   Board files read from the lab's notebook folder am13e230/bench/ (coremark/, tb/tb.c, m33_timer.h), staged next to each other
#   because the sources include "../m33_timer.h". They are not copied into this folder.
# Output: $AM13_OUT/<test>-<opt>/ (default AM13_OUT is ./out/am13e230) holding <name>.out and <name>.map. Each build prints the flash and
# RAM it uses (bytes) and the first 16 hex digits of the SHA-256 of the image bytes (<name>.bin).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
TEST="${1:?test: coremark | fft | aes | occ}"; shift
OUT="${AM13_OUT:-$PWD/out/am13e230}"
SDK="$(python3 "$REPO/tools/frl/toolpath.py" am13_sdk --path)" || exit 2
CC="$(python3 "$REPO/tools/frl/toolpath.py" ticlang --path)" || exit 2
SYSCFG="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2
BENCH="$REPO/am13e230/bench"
[ -f "$BENCH/m33_timer.h" ] || { echo "no $BENCH/m33_timer.h: the board's timer header is not in this copy"; exit 2; }
ARCH="-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
INC="-I$SDK/source/compiler/m33_ti_arm_clang -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg \
 -I$SDK/source/mathlib/fastrts -I$SDK/source/cmsis/DSP/Include -I$SDK/source"
LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release -llibti_sdk_cfg_default_m33_ti_arm_clang.a -llibarch_ti_sdk_cfg_default_m33_ti_arm_clang.a \
 -llibdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibam13e230x_m33_ti_arm_clang.a"
LINK0="$SDK/ti_sdk_config/am13e230x/default/linker_m33_ti_arm_clang.cmd"
hex() { echo $((16#$1)); }
used() { grep -E "^ +($2) +[0-9a-f]{8} " "$1" | awk '{print $4}' | while read -r h; do hex "$h"; done | awk '{s+=$1} END{printf "%d", s}'; }

mkdir -p "$OUT"; G="$OUT/gen-coremark"
if [ ! -f "$G/ti_sdk_dl_config.h" ]; then   # the exact SysConfig call the SDK's cmake makes, on TI's CoreMark example
  rm -rf "$G"; mkdir -p "$G"
  "$SYSCFG" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors --output "$G" \
    "$SDK/examples/benchmarks/coremark/am13e230x_lp/m33_nortos/example.syscfg" > "$G.log" 2>&1 || { echo "SysConfig failed: $G.log"; exit 1; }
fi

compile() { local d=$1 cf=$2; shift 2; for f in "$@"; do "$CC/bin/tiarmclang" $cf -c "$f" -o "$d/$(basename "${f%.c}").o" >> "$d.log" 2>&1 || return 1; done; }
link() { local d=$1 name=$2 linker=$3; shift 3   # link <dir> <name> <linker cmd> [extra libs]
  ( cd "$d" && "$CC/bin/tiarmclang" $ARCH ./*.o $LIBS "$@" "$linker" -Wl,--rom_model -Wl,--reread_libs -Wl,--diag_suppress=10063 \
      -Wl,-m,"$name.map" "-L$CC/lib" -llibc.a -o "$name.out" ) >> "$d.log" 2>&1; }
report() { local d=$1 name=$2   # report <dir> <name>
  "$CC/bin/tiarmobjcopy" -O binary "$d/$name.out" "$d/$name.bin"
  echo "am13e230 $(basename "$d"): flash $(used "$d/$name.map" 'FLASH_BANK[0-9]*') bytes, RAM $(used "$d/$name.map" 'RAM_[A-Z]*') bytes, sha256 $(shasum -a 256 "$d/$name.bin" | cut -c1-16)"; }

rc=0
case "$TEST" in
coremark)
  CM="$REPO/third-party/coremark"; [ -d "$CM" ] || { echo "no third-party/coremark (the EEMBC files)"; exit 2; }
  for O in ${*:-O3}; do
    D="$OUT/coremark-$O"; rm -rf "$D" "$D.log"; mkdir -p "$D" "$D/stage/coremark"
    cp "$BENCH/m33_timer.h" "$D/stage/"; cp "$BENCH/coremark/core_portme.c" "$BENCH/coremark/core_portme.h" "$BENCH/coremark/main.c" "$D/stage/coremark/"
    { echo "#define COMPILER_FLAGS \"-$O $ARCH, bare metal, 200 MHz\""; echo "#define COMPILER_VERSION \"TI Arm Clang 5.1.1.LTS\""; } > "$D/flags.h"
    CF="-$O $ARCH -g -Wall $INC -I$G -DCPU_HZ=200000000u -I$CM -I$D/stage/coremark -DITERATIONS=9000 -DPERFORMANCE_RUN=1 -DBOARD_HEADER=\\\"ti_sdk_dl_config.h\\\" -include $D/flags.h"
    ( eval "compile \"$D\" \"$CF\" $CM/core_list_join.c $CM/core_matrix.c $CM/core_state.c $CM/core_util.c $D/stage/coremark/core_portme.c $D/stage/coremark/main.c $G/*.c" &&
      eval "compile \"$D\" \"$CF -Dmain=coremark_main\" $CM/core_main.c" && link "$D" coremark "$LINK0" && report "$D" coremark ) || { echo "BUILD FAILED: coremark -$O (see $D.log)"; rc=1; }
  done;;
fft)
  for O in ${*:-O3}; do
    D="$OUT/fft-$O"; rm -rf "$D" "$D.log"; mkdir -p "$D" "$D/stage/tb"
    cp "$BENCH/m33_timer.h" "$D/stage/"; cp "$BENCH/tb/tb.c" "$D/stage/tb/"
    # the report buffer sits in .tblog (RAM_C) so a test that overruns RAM_S cannot overwrite it; stack 0x3000, as the stored runs
    sed -e "s/--stack_size=0x1000/--stack_size=0x3000/" -e "s/^    \.binit /    .tblog        : > RAM_C\n    .binit /" "$LINK0" > "$D/linker.cmd"
    grep -q "^    .tblog" "$D/linker.cmd" || { echo "could not add .tblog to the linker file"; exit 1; }
    P="$SDK/source/cmsis"; F="$REPO/portability/fft"
    CF="-$O $ARCH -g -Wall $INC -I$G -DCPU_HZ=200000000u -I$F -I$D/stage/tb -I$P/DSP/Include -I$P/Core/Include -DARM_MATH_CM33 -DTB_OPT=\\\"-$O\\\" -DTB_BUILD_ID=\\\"fft-$O---200mhz\\\""
    ( eval "compile \"$D\" \"$CF\" $F/tb_fft.c $D/stage/tb/tb.c $G/*.c" && link "$D" fft "$D/linker.cmd" -llibCMSISDSP_m33_ti_arm_clang.a && report "$D" fft ) || { echo "BUILD FAILED: fft -$O (see $D.log)"; rc=1; }
  done;;
aes)
  # tiny-AES-c at the pinned commit (fetch_tiny_aes.sh, AES_VENDOR names an existing copy); SysConfig file: TI's crcp_checksum example
  V="$("$REPO/portability/pqc-aes/fetch_tiny_aes.sh")" || { echo "could not get tiny-AES-c"; exit 2; }
  GC="$OUT/gen-crcp"
  if [ ! -f "$GC/ti_sdk_dl_config.h" ]; then
    rm -rf "$GC"; mkdir -p "$GC"
    "$SYSCFG" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors --output "$GC" \
      "$SDK/examples/driverlib/crcp/crcp_checksum/am13e230x_lp/m33_nortos/example.syscfg" > "$GC.log" 2>&1 || { echo "SysConfig failed: $GC.log"; exit 1; }
  fi
  for O in ${*:-O2}; do
    D="$OUT/aes-$O"; rm -rf "$D" "$D.log"; mkdir -p "$D" "$D/stage/crypto"
    cp "$BENCH/m33_timer.h" "$D/stage/"; cp "$BENCH/crypto/main.c" "$D/stage/crypto/"
    CF="-$O $ARCH -g -Wall $INC -I$GC -DCPU_HZ=200000000u -I$V -I$D/stage/crypto"
    ( eval "compile \"$D\" \"$CF\" $D/stage/crypto/main.c $GC/*.c" && link "$D" crypto "$LINK0" && report "$D" crypto ) || { echo "BUILD FAILED: aes -$O (see $D.log)"; rc=1; }
  done;;
occ)
  # the model sources are the ones shipped in portability/ai-inference/models (the same files as the lab's uci-room-occupancy folders)
  MD="$REPO/portability/ai-inference/models"
  for m in ${*:-occ_cnn_500 occ_cnn_2k occ_cnn_8k occ_cnn_30k}; do
    [ -f "$MD/$m/$m.c" ] || { echo "unknown model $m (occ_cnn_500 occ_cnn_2k occ_cnn_8k occ_cnn_30k)"; rc=2; continue; }
    for O in O3 Os; do
      D="$OUT/occ-$m-$O"; rm -rf "$D" "$D.log"; mkdir -p "$D" "$D/stage/occupancy"
      cp "$BENCH/m33_timer.h" "$D/stage/"; cp "$BENCH/occupancy/main.c" "$D/stage/occupancy/"
      CF="-$O $ARCH -g -Wall $INC -I$G -DCPU_HZ=200000000u -I$MD/$m -DM=$m -DBOARD_HEADER=\\\"ti_sdk_dl_config.h\\\" -DAM13_DEVICE_INIT"
      ( eval "compile \"$D\" \"$CF\" $D/stage/occupancy/main.c $MD/$m/$m.c $G/*.c" && link "$D" occupancy "$LINK0" && report "$D" occupancy ) || { echo "BUILD FAILED: $m -$O (see $D.log)"; rc=1; }
    done
  done;;
*) echo "unknown test $TEST (coremark | fft | aes | occ)"; exit 2;;
esac
exit $rc
