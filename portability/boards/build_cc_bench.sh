#!/bin/bash
# Written 2026-12-20. This script only builds; it never touches a probe, a serial port or a board. Its cc2755p10 images foc-O2, fft and
# ai_occ_c-O3 RAN on that board on 2026-12-20, and the same three cc2340r5 images RAN on that board the same day.
# Build one of the lab's shared bench tests as an image for the LP-EM-CC2755P10 or the LP-EM-CC2340R5, with tools found the way frl
# finds them (toolpath.py), for the comparison folders' build scripts (control-loop, fft, ai-inference, coremark).
#   ./build_cc_bench.sh <board> <test> [image-variant words]
#   board: cc2755p10 | cc2340r5      test: foc | fft | ai_occ | dhrystone | math | ... (a folder in cc2340r5/bench/tests)
#   words: only images whose name-variant contains one of them (as in cc2340r5/bench/build.sh), for example ai_occ_c-O3 or foc-O2
# The recipes, harness (cc2340r5/bench/lib) and SysConfig files (<board>/bench/board) are the lab's own, used unchanged; this file
# only sets what cc2340r5/bench/build.sh and cc2755p10/bench/build.sh set: SDK, SysConfig, compiler and core flags.
# Tools: F3 SDK 9.21.00.36, SysConfig 1.26.3 (another installed version is used, with a note), TI Arm Clang 5.1.1.LTS; FRL_F3_SDK,
# FRL_SYSCONFIG, FRL_TICLANG, FRL_MSPM33_SDK and FRL_MSPM0_SDK (the CMSIS-DSP archives of the fft test) name other places.
# Output: $CC_BENCH_OUT/<board>/out/<test>-<variant>/ (default CC_BENCH_OUT is ./out/ccbench): image.out, image.hex, image.map,
# build.log, ccfg.txt, build-id.txt, and out/images.csv with the flash and RAM each image uses. The CCFG check of build-lib.sh
# (debug port, chip erase, flash program stay allowed) is part of the build.
set -u
HERE0="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE0/../.." && pwd)"; TP="$REPO/tools/frl/toolpath.py"
BOARD="${1:?board: cc2755p10 or cc2340r5}"; TEST="${2:?test: foc fft ai_occ ...}"; shift 2
SRC="$REPO/$BOARD/bench"
case "$BOARD" in cc2755p10|cc2340r5) ;; *) echo "board must be cc2755p10 or cc2340r5"; exit 2;; esac
[ -f "$REPO/cc2340r5/bench/tests/$TEST/recipe.sh" ] || { echo "no recipe cc2340r5/bench/tests/$TEST"; exit 2; }
SDK="$(python3 "$TP" f3_sdk --version 9.21.00.36 --path)" || exit 2
SYSCFG_TOOL="$(python3 "$TP" sysconfig --version 1.26.3)" || exit 2
CGT="$(python3 "$TP" ticlang --version 5.1.1.LTS --path)" || exit 2
CMSIS_M33_ROOT="$(python3 "$TP" mspm33_sdk --path 2>/dev/null)/source/third_party/CMSIS"
CMSIS_M0_ROOT="$(python3 "$TP" mspm0_sdk --path 2>/dev/null)/source/third_party/CMSIS"
export CMSIS_M33_ROOT CMSIS_M0_ROOT
if [ "$BOARD" = cc2755p10 ]; then
	TFM_INC="-I$SDK/tfm_s/build/cc27xxx10/production_full/Release/export/tfm/inc -I$SDK/source/third_party/tfm/interface/include"
	ARCH="-mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 $TFM_INC -Wl,--search_path=$SDK/tfm_s"
else
	ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft"
fi
LINKER=board/lpf3_nortos.cmd
CCFG_KIND=cc23
HERE="${CC_BENCH_OUT:-$PWD/out/ccbench}/$BOARD"; mkdir -p "$HERE"; ln -sfn "$SRC/board" "$HERE/board"
LIB="$REPO/cc2340r5/bench/lib"; TESTS="$REPO/cc2340r5/bench/tests"
FILTER="$*"; DONE_R=""
if [ "$BOARD" = cc2340r5 ] && [ "$TEST" = ai_occ ]; then
	# The model archives of the stored rows are not in the repository. Build them the way build_occ.sh (ai-inference) does for the
	# Cortex-M0+ boards: the model's C source with TI Arm Clang 4.0.4.LTS and the archive's own options, -Os and -O3, then tiarmar.
	CC4="$(python3 "$TP" ticlang --version 4.0.4.LTS --path)" || exit 2
	case "$("$CC4/bin/tiarmclang" --version | head -1)" in *4.0.4*) ;; *) echo "NOTE: TI Arm Clang 4.0.4.LTS is not installed; the model archives are built with the compiler above, so the image bytes may differ from the stored rows' images.";; esac
	OPT4="-mcpu=cortex-m0plus -march=thumbv6m -mtune=cortex-m0plus -mthumb -mfloat-abi=soft -Wno-return-type -ffp-contract=off -ffunction-sections -fdata-sections"
	U="$REPO/mspm0g3507/mcu-bench/edgeai/uci-room-occupancy"; export OCC_ARCHIVES="$HERE/occ-archives"
	for m in occ_cnn_500 occ_cnn_2k occ_cnn_8k occ_cnn_30k; do
		mkdir -p "$OCC_ARCHIVES/$m"
		for o in Os O3; do
			f=model.a; [ $o = O3 ] && f=model_O3.a
			( cd "$OCC_ARCHIVES/$m" && rm -f "$m.$o.o" "$f" && "$CC4/bin/tiarmclang" $OPT4 -$o -I"$U/$m" -c "$U/$m/$m.c" -o "$m.$o.o" && "$CC4/bin/tiarmar" rcs "$f" "$m.$o.o" ) || { echo "archive build failed: $m -$o"; exit 1; }
		done
	done
fi
echo "SDK $SDK | SysConfig $SYSCFG_TOOL | compiler $CGT"
. "$LIB/build-lib.sh"
. "$TESTS/$TEST/recipe.sh"
column -s, -t < "$HERE/out/images.csv" | cut -c1-200
echo "images in $HERE/out"
