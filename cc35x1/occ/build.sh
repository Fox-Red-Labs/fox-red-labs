#!/bin/bash
# Build the occupancy-model harness (occ_run.c) for the LP-EM-CC35X1 at -Os and -O3, into out/cc35x1/occ/<opt>.
# Copies TI's drivers/uart2echo, swaps in the harness and the four model sources, builds with the SDK makefile.
set -u
# This only builds; it never touches a probe, a serial port or a board. Tools are found the way frl finds them
# (tools/frl/toolpath.py): Wi-Fi SDK 10.20.00.39, Wi-Fi Toolbox 4.3.23, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS. The image does not
# start the radio or join a network: it is TI's drivers/uart2echo example with the occupancy harness in its place.
# Output: $CC35_OUT/occ/<opt>/ (default CC35_OUT is ./out/cc35x1); the image is <opt>/freertos/ticlang/uart2echo.out and the
# Toolbox's settings file for the run script is <opt>/freertos/ticlang/toolbox/tool_settings.json.
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; RUN="${CC35_OUT:-$PWD/out/cc35x1}/occ"; TP="$REPO/tools/frl/toolpath.py"
SDK="$(python3 "$TP" wifi_sdk --path)" || exit 2; TB="$(python3 "$TP" wifi_toolbox --path)" || exit 2
SYSCFG="$(python3 "$TP" sysconfig --version 1.28.0)" || exit 2; CGT="$(python3 "$TP" ticlang --version 5.1.1.LTS --path)" || exit 2
U="$REPO/mspm0g3507/mcu-bench/edgeai/uci-room-occupancy"
for o in ${*:-Os O3}; do
	C="$RUN/$o"; rm -rf "$C"; mkdir -p "$RUN"; cp -R "$SDK/examples/rtos/LP_EM_CC35X1/drivers/uart2echo" "$C" 2>/dev/null   # cp may warn that it cannot copy a folder's mode; the check below is the test
	[ -f "$C/freertos/ticlang/makefile" ] || { echo "$o: copy of the SDK example failed"; continue; }
	cp "$HERE/occ_run.c" "$C/uart2echo.c"
	sed -i '' 's/^#define THREADSTACKSIZE 1024/#define THREADSTACKSIZE 4096/' "$C/freertos/main_freertos.c"
	M="$C/freertos/ticlang/makefile"
	sed -i '' -e "s#^OBJECTS = uart2echo.obj#OBJECTS = uart2echo.obj occ_cnn_500.obj occ_cnn_2k.obj occ_cnn_8k.obj occ_cnn_30k.obj#" \
		-e "s#^    -Oz \\\\#    -$o -ffp-contract=off -I$U \\\\#" "$M"
	cat >> "$M" <<MAKE

vpath %.c $U/occ_cnn_500 $U/occ_cnn_2k $U/occ_cnn_8k $U/occ_cnn_30k
occ_%.obj: occ_%.c \$(SYSCFG_H_FILES)
	\$(CC) \$(CFLAGS) -I$U/\$* -c \$< -o \$@
MAKE
	d="$C/freertos/ticlang"
	make -C "$d" SIMPLELINK_WIFI_SDK_INSTALL_DIR="$SDK" SIMPLELINK_WIFI_TOOLBOX_INSTALL_DIR="$TB" SYSCONFIG_TOOL="$SYSCFG" TICLANG_ARMCOMPILER="$CGT" GCC_ARMCOMPILER= > "$RUN/$o.log" 2>&1 \
		|| { echo "$o FAILED"; grep -m3 -i "error" "$RUN/$o.log"; continue; }
	# The Toolbox image step: it writes toolbox/tool_settings.json and the signed bundle that run_occ.py cc35x1 programs. The same
	# line as cc35x1/bench/speed/build_test.sh. Without it the run stops with "no .../toolbox/tool_settings.json" (found 2026-12-20).
	make -s -f "$TB/scripts/makefile" all SDK_DIR="$SDK" SYSCONFIG_ARTIFACT="$d" BUILD_DIR="$d" BUILD_ARTIFACT="$d/uart2echo.out" TOOLBOX_DIR="$TB" > "$RUN/$o.img.log" 2>&1 \
		|| { echo "$o image builder FAILED (see $RUN/$o.img.log)"; continue; }
	echo "$o ok: $d/toolbox/tool_settings.json ($("$CGT/bin/tiarmsize" "$d/uart2echo.out" | tail -1 | awk '{print $1" B code+const, "$3" B bss"}'))"
done
