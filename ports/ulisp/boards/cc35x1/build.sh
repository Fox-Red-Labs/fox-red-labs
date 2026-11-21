#!/bin/bash
# Build uLisp for the LP-EM-CC35X1 (CC3551E, Cortex-M33 160 MHz) with TI Arm Clang, Wi-Fi SDK 10.20.00.39 and FreeRTOS, as a copy of the
# SDK's drivers/uart2echo example (the way cc35x1/bench/speed/build_test.sh builds the bench images). BUILD ONLY: never touches a board.
#   ports/ulisp/boards/cc35x1/build.sh   -> $OUT/ex/freertos/ticlang/{uart2echo.out,toolbox/tool_settings.json}, size.txt (OUT default ./out)
# Env: WORKSPACE (objects of 8 bytes, default 2800 = the 32 kB MSPM0 builds), OPT (default -Os), AUTOEXEC (Lisp text run 500 ms after reset).
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../../.." && pwd)"; UL="$REPO/ports/ulisp"
OPT="${OPT:--Os}"; WS="${WORKSPACE:-2800}"; STACK=${STACK:-65532}   # a multiple of 4 below 65536: the SDK's pthread_create casts the byte count to uint16_t
SDK=/Applications/ti/simplelink_wifi_sdk_10_20_00_39; TB=/Applications/ti/simplelink_wifi_toolbox_macos_4_3_23
SYSCFG=/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh; CGT=/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS
OUT="${OUT:-$PWD/out}"; rm -rf "$OUT"; mkdir -p "$OUT"; X="$OUT/ex"
python3 -c 'import sys' && FRL_STACKDIFF=${STACKDIFF:-1800} FRL_ENDSTACK=__stack python3 "$UL/patches/apply.py" "$OUT/src" > /dev/null
# the stack check compares the stack pointer with the thread's own stack floor (set in mainthread.cpp), not a linker symbol
sed -i '' 's/(uint32_t)&ENDSTACK/frl_stack_floor/' "$OUT/src/ulisp-arm.cpp"
grep -q frl_stack_floor "$OUT/src/ulisp-arm.cpp" || { echo "stack check patch not applied"; exit 1; }
cp -R "$SDK/examples/rtos/LP_EM_CC35X1/drivers/uart2echo" "$X"; cp "$HERE/board.c" "$X/uart2echo.c"; cp "$HERE/ulisp.syscfg" "$X/freertos/uart2echo.syscfg"
cp "$HERE/compat.h" "$HERE/mainthread.cpp" "$UL/shim/arduino_shim.cpp" "$UL/shim/"*.h "$OUT/src/ulisp-arm.cpp" "$X/"
[ -n "${AUTOEXEC:-}" ] && python3 -c 'import sys,json; print("#define FRL_AUTOEXEC " + json.dumps(sys.argv[1] + "\r"))' "$AUTOEXEC" > "$X/autoexec.h"
LED=""; [ -n "${AUTOEXEC:-}" ] && LED="-DFRL_LED_OUT"
sed -i '' "s/^#define THREADSTACKSIZE 1024/#define THREADSTACKSIZE $STACK/" "$X/freertos/main_freertos.c"
M="$X/freertos/ticlang/makefile"
sed -i '' -e "s#^OBJECTS = uart2echo.obj#OBJECTS = uart2echo.obj ulisp.obj shim.obj mainthread.obj#" \
	-e "s#^    -Oz \\\\#    $OPT -I$X $LED -DFRL_THREAD_STACK=$STACK \\\\#" "$M"
CXX='$(CC) $(CFLAGS) -x c++ -std=gnu++17 -fno-exceptions -fno-rtti -include '"$X"'/compat.h -DFRL_MSPM0 -DFRL_WORKSPACE='"$WS"' -w'
cat >> "$M" <<MAKE

ulisp.obj: $X/ulisp-arm.cpp \$(SYSCFG_H_FILES)
	$CXX -c \$< -o \$@
shim.obj: $X/arduino_shim.cpp \$(SYSCFG_H_FILES)
	$CXX -c \$< -o \$@
mainthread.obj: $X/mainthread.cpp \$(SYSCFG_H_FILES)
	$CXX -c \$< -o \$@
MAKE
make -C "$X/freertos/ticlang" SIMPLELINK_WIFI_SDK_INSTALL_DIR="$SDK" SIMPLELINK_WIFI_TOOLBOX_INSTALL_DIR="$TB" SYSCONFIG_TOOL="$SYSCFG" TICLANG_ARMCOMPILER="$CGT" GCC_ARMCOMPILER= > "$OUT/build.log" 2>&1 \
	|| { echo "BUILD FAILED"; grep -m10 -iE "error|undefined" "$OUT/build.log"; exit 1; }
d="$X/freertos/ticlang"
make -s -f "$TB/scripts/makefile" all SDK_DIR="$SDK" SYSCONFIG_ARTIFACT="$d" BUILD_DIR="$d" BUILD_ARTIFACT="$d/uart2echo.out" TOOLBOX_DIR="$TB" > "$OUT/img.log" 2>&1 \
	|| { echo "image builder FAILED (see $OUT/img.log)"; exit 1; }
read t dd b _ < <("$CGT/bin/tiarmsize" "$d/uart2echo.out" | tail -1)
echo "cc35x1 flash_code_const=$t data=$dd bss=$b workspace_objects=$WS workspace_bytes=$((WS*8)) thread_stack_bytes=$STACK opt=$OPT" | tee "$OUT/size.txt"
echo "image: $d/toolbox/tool_settings.json"
