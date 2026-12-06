#!/bin/bash
# bash build.sh  -> out/pika.out (LP-MSPM0L1306: PikaPython kernel + PikaStdLib + board module, prompt on UART0).
# Never touches a probe or a board. The pre-compiler (upstream's Rust tools/pikaCompiler) is built once with the
# Rust toolchain (cargo on PATH, or RUST_ENV) and run here to make gen/pikascript/pikascript-api (kept in third-party/pikapython/api/).
# Env: HEAP=<bytes> (default 1400), STACK=<bytes> (default 1024), OPT=-Os, CFG=<config header dir> (default board), OUT=out
set -e
cd "$(dirname "$0")"
REPO="$(cd ../.. && pwd)"; TOOLPATH="$REPO/tools/frl/toolpath.py"   # finds the TI tools; FRL_MSPM0_SDK, FRL_TICLANG, FRL_SYSCONFIG override
SDK=${SDK:-$(python3 "$TOOLPATH" mspm0_sdk --path)} || exit 2
TC=${TC:-$(python3 "$TOOLPATH" ticlang --path --version 5.1.1.LTS)} || exit 2   # the README sizes are for 5.1.1.LTS; 4.0.4.LTS links 16 B smaller
SYSCFG=${SYSCFG:-$(python3 "$TOOLPATH" sysconfig --version 1.28.0)} || exit 2
TP=../../third-party/pikapython
OPT=${OPT:--Os}; STACK=${STACK:-1024}; HEAP=${HEAP:-1400}; OUT=${OUT:-out}; CFG=${CFG:-board}
G=gen/pikascript
mkdir -p "$OUT" gen
rm -f "${OUT:?}"/*.obj
if [ "${REGEN:-0}" = 1 ] || [ ! -d "$TP/api/pikascript-api" ]; then
  # The project's pre-compiler is two parts: a Rust library (tools/pikaCompiler, makes the C binding files from the .pyi files)
  # linked into a C program (tools/pikaByteCodeGen, compiles main.py to bytecode and writes the module archive as C).
  # No prebuilt macOS binary exists upstream; both are built here from source. Rust comes from your cargo install.
  [ -z "${RUST_ENV:-}" ] || . "$RUST_ENV"; export CARGO_TARGET_DIR="${CARGO_TARGET_DIR:-$PWD/gen/rust-target}"   # RUST_ENV: a file that puts cargo on PATH, if yours is not already
  [ -f $CARGO_TARGET_DIR/release/libpikabinder.a ] || (cd $TP/compiler && cargo build --release --lib --offline 2>&1 | tail -1)
  mkdir -p gen/bcg gen/bcg/pikascript; ln -sfn "$(cd $TP/src && pwd)" gen/bcg/pikascript/pikascript-core; echo 'void pika_binder(void);' > gen/bcg/libpikabinder.h; cp board/pika_config.h gen/bcg/pika_config.h; echo 'unsigned char pikaModules_py_a[16] = {0};' > gen/bcg/stub.c
  # -D__linux=1 only so the host tool's file functions work on the Mac; the board image does not use it
  cc -O1 -D__linux=1 ${STRUCT:+-DPIKA_BUILTIN_STRUCT_ENABLE=1} -include stdio.h -Dpika_platform_snprintf=snprintf -DPIKA_CONFIG_ENABLE -DCROSS_BUILD -w -Igen/bcg -I$TP/src $TP/src/*.c $TP/compiler/bytecodegen_main.c gen/bcg/stub.c \
     $CARGO_TARGET_DIR/release/libpikabinder.a -lpthread -ldl -o gen/bcg/pikaByteCodeGen
  rm -rf $G; mkdir -p $G; BC=${BC:-0} python3 host/trim_pyi.py $TP/lib/PikaStdLib board/pyi; cp board/pyi/*.pyi $TP/src/PikaObj.pyi $G/
  cp board/board.pyi board/main.py $G/; [ -d board/py ] && cp board/py/*.py $G/; : > $G/requestment.txt
  (cd $G && ../bcg/pikaByteCodeGen) > "$OUT"/precompile.log 2>&1
  rm -rf $TP/api; mkdir -p $TP/api; cp -R $G/pikascript-api $TP/api/
fi
API=$TP/api/pikascript-api
$SYSCFG --compiler ticlang --product "$SDK/.metadata/product.json" --output "$OUT" board/l1306.syscfg >"$OUT"/sysconfig.log 2>&1
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK\n--heap_size=${HEAPLD:-$HEAP}/" "$OUT"/device_linker.cmd > "$OUT"/linker.cmd
# FLASHLEN=0x40000 links an image too big for the chip so the map shows where the bytes go (never flashed)
[ -n "$FLASHLEN" ] && sed -i '' -E "s/(FLASH +\(RX\) +: origin = 0x00000000, length = )0x[0-9A-Fa-f]+/\1$FLASHLEN/" "$OUT"/linker.cmd
CC="$TC/bin/tiarmclang"
CF="$OPT -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -Wno-unused-function -Wno-unused-variable -gdwarf-3 -ffunction-sections -fdata-sections @$OUT/device.opt \
 -DPIKA_CONFIG_ENABLE ${STRUCT:+-DPIKA_BUILTIN_STRUCT_ENABLE=1} ${BC:+-DPIKA_BYTECODE_ONLY_ENABLE=1 -DHEAP_BYTES=$HEAP -DPIKA_ARG_NUM_MAX=${ARGMAX:-6}} -DSTACK_BYTES=$STACK -I$CFG -I$OUT -I$API -I$TP/src -I$TP/lib/PikaStdLib -Iboard/stub -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source $CFX"
SRCS="$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l130x_ticlang.c board/main.c ${LIBCMIN:-board/libc_min.c} $OUT/ti_msp_dl_config.c"
for f in $TP/src/*.c; do
  # BC=1: bytecode only, the parser is not linked; board/bc_stub.c answers the one call into it
  if [ "${BC:-0}" = 1 ]; then case $f in */PikaParser.c) continue;; esac; fi
  SRCS="$SRCS $f"
done
if [ "${BC:-0}" = 1 ]; then SRCS="$SRCS board/bc_stub.c"; [ -z "$NOBM" ] && SRCS="$SRCS board/heap_bm.c"; fi
if [ "${BC:-0}" = 1 ]; then
  # bytecode only: the test programs go in as plain arrays (no module library, no pikaPythonInit)
  python3 host/mk_bc_table.py "$API" "$OUT"/bc_tests.c | tee "$OUT"/bc_table.log
  SRCS="$SRCS $API/__pikaBinding.c $OUT/bc_tests.c"
else
  SRCS="$SRCS $API/__pikaBinding.c $API/pikaScript.c $API/__asset_pikaModules_py_a.c"
fi
for f in $TP/lib/PikaStdLib/*.c; do h=$(basename ${f%.c}); [ "$h" = PikaDebuger_Debuger ] && h=PikaDebug_Debuger; [ -f "$API/$h.h" ] && SRCS="$SRCS $f"; done   # only the classes the interface files still declare
SRCS="$SRCS $(ls $API/*.c | grep -v -e __pikaBinding -e pikaScript.c -e __asset -e bc_tests || true)"
# bytecode build: PikaPlatform.c is compiled with stdout not defined (board/nostdout.h), which keeps TI's 240-byte stdio table out of RAM
for f in $SRCS; do X=""; [ "${BC:-0}" = 1 ] && [ "$(basename $f)" = PikaPlatform.c ] && X="-include board/nostdout.h"
  $CC $CF $X -c $f -o "$OUT"/$(basename ${f%.c}).obj || exit 1; done
$CC -Wl,-u,_c_int00 "$OUT"/*.obj -Wl,--unused_section_elimination=on -ldevice.cmd.genlibs -L"$SDK/source" -L"$OUT" "$OUT"/linker.cmd \
  -Wl,-m,"$OUT"/pika.map -Wl,--rom_model -Wl,--warn_sections -L"$TC/lib" -llibc.a -o "$OUT"/pika.out 2>&1 | tee "$OUT"/link.log | head -40
[ -f "$OUT"/pika.out ] && "$TC/bin/tiarmsize" "$OUT"/pika.out | tee "$OUT"/size.txt
exit 0
