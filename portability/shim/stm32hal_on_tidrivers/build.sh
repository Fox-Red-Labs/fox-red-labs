#!/bin/bash
# Build one STM32-HAL-style program for a SimpleLink F3 LaunchPad (LP-EM-CC2755P10 by default) against the TI Drivers backend, from the terminal.
#   OUT=<folder> BOARD=cc2755p10 build.sh <name> <syscfg> <source files or folders...> [-DFLAGS] [-Iinclude-dirs]
# The program's own main() is renamed st_main and runs in the SDK's FreeRTOS main thread (fr_main.c); its SVC_Handler, PendSV_Handler and SysTick_Handler are renamed (FreeRTOS owns those vectors); ST header names its sources include are
# forwarded to the layer by fwd_headers.py. Needs the F3 SDK, SysConfig and TI Arm Clang (found like frl finds them).
# Output: $OUT/<name>/<name>.out and .hex (CRC patched by the SDK's crc_tool). Build jobs: one make at a time.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"
BOARD="${BOARD:-cc2755p10}"
NAME="$1"; SYSCFG="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"; shift 2
case "$BOARD" in cc2755p10) EX=LP_EM_CC2755P10;; cc2340r5) EX=LP_EM_CC2340R5;; *) echo "unknown BOARD $BOARD"; exit 1;; esac
SDKSRC="$(python3 "$REPO/tools/frl/toolpath.py" f3_sdk)"; SDK="${SDKSRC%/source/ti/drivers}"
CGT="$(python3 "$REPO/tools/frl/toolpath.py" ticlang)"; CGT="${CGT%/bin/tiarmclang}"
SC="$(ls -d /Applications/ti/sysconfig_1.2* | tail -1)/sysconfig_cli.sh"
MSPM0="${MSPM0:-$REPO/portability/shim/stm32hal_on_mspm0}"      # the MSPM0 layer folder; set MSPM0 to a git archive of a commit to build against a fixed copy (other sessions edit the working tree)
OUT="${OUT:-$HERE/out}/$NAME"; rm -rf "$OUT"; mkdir -p "$OUT"
cp -R "$SDK/examples/rtos/$EX/drivers/empty" "$OUT/e"; rm -rf "$OUT/e/freertos/gcc" "$OUT/e/freertos/iar"
cp "$SYSCFG" "$OUT/e/freertos/empty.syscfg"; cp "$HERE/fr_main.c" "$OUT/e/empty.c"
sed -i '' 's/THREADSTACKSIZE 1024/THREADSTACKSIZE 6144/' "$OUT/e/freertos/main_freertos.c"      # the ST program runs in this thread: printf needs more than 1 kB
# the board's instance table, from the SysConfig output
mkdir -p "$OUT/gen"; "$SC" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$OUT/gen" "$SYSCFG" > "$OUT/sysconfig.log" 2>&1 || { tail -5 "$OUT/sysconfig.log"; exit 1; }
python3 "$HERE/gen_instances.py" "$OUT/gen/ti_drivers_config.h" > "$OUT/gen/st_tidrivers_map.h"
SRCS=(); EXTRA=(); INCS=()
for a in "$@"; do case "$a" in -I*) INCS+=("$(cd "${a#-I}" && pwd)"); EXTRA+=("-I$(cd "${a#-I}" && pwd)");; -*) EXTRA+=("$a");; *) a="$(cd "$(dirname "$a")" && pwd)/$(basename "$a")"; if [ -d "$a" ]; then for f in "$a"/*.c; do SRCS+=("$f"); done; else SRCS+=("$a"); fi;; esac; done
python3 - "$OUT" "$HERE" "$MSPM0" "${SRCS[@]}" -- "${EXTRA[@]}" <<'PY'
import sys, os, re, shlex
q = shlex.quote; esc = lambda x: x.replace(" ", "\\ ")      # q for the shell recipe, esc for a make prerequisite
out, here, mspm0 = sys.argv[1:4]; rest = sys.argv[4:]; k = rest.index("--"); srcs, extra = rest[:k], rest[k + 1:]
sys.path.insert(0, mspm0); import fwd_headers
incs = [x[2:] for x in extra if x.startswith("-I")]
body = '/* forwards an ST header name to the TI Drivers layer */\n#include "stm32_hal_tidrivers.h"\n'
fwd = os.path.join(out, "fwd"); fwd_headers.write(fwd, sorted(set([os.path.dirname(s) for s in srcs] + incs)), body, os.path.join(here, "include"))
mk = os.path.join(out, "e/freertos/ticlang/makefile"); t = open(mk).read()
layer = [os.path.join(here, f) for f in ("stm32_hal_tidrivers.c", "tidrv_shared_compat.c", "tidrv_shared_extra.c", "tidrv_shared_ll.c")]
flags = " ".join(["-I" + q(x) for x in (here, mspm0, fwd, here + "/include", os.path.join(out, "e"), out + "/gen")]) + " -include " + q(here + "/stm32_hal_tidrivers.h")
objs, rules = [], []
for i, s in enumerate(srcs):
    o = "st%d.obj" % i; objs.append(o)
    rules.append("%s: %s $(SYSCFG_H_FILES)\n\t@ echo Building $@\n\t$(V) $(CC) $(CFLAGS) %s -Dmain=st_main -DSVC_Handler=st_SVC_Handler -DPendSV_Handler=st_PendSV_Handler -DSysTick_Handler=st_SysTick_Handler %s -c $< -o $@\n" % (o, esc(s), flags, " ".join(q(x) for x in extra)))
for i, s in enumerate(layer):
    o = "ly%d.obj" % i; objs.append(o)
    rules.append("%s: %s $(SYSCFG_H_FILES)\n\t@ echo Building $@\n\t$(V) $(CC) $(CFLAGS) %s -Wno-unused-function %s -c $< -o $@\n" % (o, esc(s), flags, " ".join(q(x) for x in extra)))
assert t.count("OBJECTS = empty.obj ") == 1 and t.count("$(NAME).out: $(OBJECTS)") == 1, "the SDK makefile changed: the object list or the link rule was not found exactly once"
t = t.replace("OBJECTS = empty.obj ", "OBJECTS = empty.obj " + " ".join(objs) + " ", 1)
t = t.replace("$(NAME).out: $(OBJECTS)", "\n".join(rules) + "\n$(NAME).out: $(OBJECTS)", 1)
open(mk, "w").write(t)
PY
{ make -C "$OUT/e/freertos/ticlang" SIMPLELINK_LOWPOWER_F3_SDK_INSTALL_DIR="$SDK" SYSCONFIG_TOOL="$SC" TICLANG_ARMCOMPILER="$CGT" GCC_ARMCOMPILER= > "$OUT/build.log" 2>&1; } || { grep -m10 "error\|Error" "$OUT/build.log"; exit 1; }
cp "$OUT/e/freertos/ticlang/empty.out" "$OUT/$NAME.out"; cp "$OUT/e/freertos/ticlang/empty.hex" "$OUT/$NAME.hex"; cp "$OUT/e/freertos/ticlang/empty.map" "$OUT/$NAME.map"
"$CGT/bin/tiarmsize" "$OUT/$NAME.out" | tail -2
echo "built $OUT/$NAME.out"
