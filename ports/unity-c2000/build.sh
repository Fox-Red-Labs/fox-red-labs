#!/bin/bash
# Unity v2.7.0 on the LAUNCHXL-F2800137 (C28x, 120 MHz) with cl2000 25.11.1.LTS and C2000Ware 26.02. BUILD ONLY: never touches a probe or a board.
#   [SUITE=suite_check] [RUNG=default] [PATCH=1] [OUT=<folder>] bash build.sh   -> $OUT/<suite>-<rung>[-patched]/unity.out, unity.map, build.log, size.txt
# SUITE is a file in tests/ without .c. RUNG is a row of rungs.sh (a sed program that edits a copy of board/unity_config.h). PATCH=1 applies patches/unity-c28x.patch to a copy of third-party/unity.
# OPT (default 2), STACKWORDS (default 0x800), GEN_ARGS (runner options) and FRL_C2000WARE / FRL_C2000_CGT (tool folders, tools/frl/toolpath.py) are optional.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
C2K="$(tp c2000ware --path)" || exit 2
CGT="$(tp c2000_cgt --path)" || exit 2
SUITE="${SUITE:-suite_check}"; RUNG="${RUNG:-default}"; SEDP="$(bash "$HERE/rungs.sh" "$RUNG")" || exit 2
NAME="$SUITE-$RUNG${PATCH:+-patched}"
OUT="${OUT:-$HERE/out}"; W="$OUT/$NAME"; rm -rf "$W"; mkdir -p "$W/o" "$W/unity" "$W/cfg"
cp "$REPO/third-party/unity/src/"*.[ch] "$W/unity/"
if [ -n "${PATCH:-}" ]; then ( cd "$W/unity" && patch -s -p1 < "$HERE/patches/unity-c28x.patch" ) || { echo "PATCH FAILED"; exit 1; }; fi
cd "$W"
# the config of this build: board/unity_config.h, edited by the rung's sed program
sed "${SEDP:-}" "$HERE/board/unity_config.h" > cfg/unity_config.h
# the runner generator follows #ifdef blocks of the suite by -D names: the names the config defines are passed to it
GD=""; for n in UNITY_SUPPORT_64 UNITY_INCLUDE_DOUBLE UNITY_INCLUDE_PRINT_FORMATTED; do grep -q "^#define $n" cfg/unity_config.h && GD="$GD -D$n"; done
( cd "$HERE/tests" && python3 "$HERE/host/gen_runner.py" "$SUITE.c" "$W/runner.c" --defs="$GD" ${GEN_ARGS:-} ) 2>runner.log
CF="-v28 -ml -mt --float_support=fpu32 --abi=eabi --opt_level=${OPT:-2} --opt_for_speed=0 --c11 --gen_func_subsections=on --define=CPU1 --define=_FLASH --define=USE_PLL_SRC_XTAL --diag_suppress=10063 --diag_wrap=off -I$CGT/include"
CFG="--define=UNITY_INCLUDE_CONFIG_H"
CW="--define=_LAUNCHXL_F2800137 --define=F280013x=1 -I$C2K -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib"
: > build.log; ok=1
cc() { local o="$1"; shift; echo "cl2000 $*" >> build.log; "$CGT/bin/cl2000" $CF "$@" --output_file=o/$o.obj >> build.log 2>&1 || { ok=0; echo "FAILED: $o" >> build.log; }; }
UI="-I$W/unity -I$W/cfg -I$HERE/board"
for f in "$W/unity/unity.c" "$HERE/tests/$SUITE.c" "$W/runner.c" "$HERE/board/report.c"; do cc "$(basename "${f%.c}")" $UI $CFG -I"$HERE/tests" -c "$f"; done
cc board $CW -I"$HERE/board" -c "$HERE/board/board.c"
cc device_c $CW -c "$C2K/device_support/f280013x/common/source/device.c"
cc codestart $CW -c "$C2K/device_support/f280013x/common/source/f280013x_codestartbranch.asm"
if [ $ok = 1 ]; then "$CGT/bin/cl2000" $CF -z --entry_point code_start --stack_size=${STACKWORDS:-0x800} --heap_size=0 -i"$CGT/lib" -i"$C2K" --reread_libs --rom_model \
  -m unity.map -o unity.out o/*.obj "$HERE/board/f2800137_unity.cmd" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a >> build.log 2>&1 || ok=0; fi
if [ $ok = 0 ]; then echo "BUILD FAILED ($NAME)"; grep -E "error|FAILED|undefined|overflow|cannot|unresolved" build.log | head -${SHOW:-30}; exit 1; fi
echo "compiler warnings: $(grep -c 'warning' build.log)"
python3 "$HERE/host/map_sizes.py" unity.map "$NAME" | tee size.txt
echo "built $W/unity.out"
