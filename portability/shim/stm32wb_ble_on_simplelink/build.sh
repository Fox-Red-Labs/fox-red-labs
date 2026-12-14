#!/bin/bash
# Builds one of ST's BLE applications (STM32WB, Cube application files unchanged) for a TI LaunchPad, from TI's basic_ble example.
#   ./build.sh <board> <app> [--check]      board: cc2340r5 | cc2755p10     app: p2pServer | HeartRate | ... (a folder BLE_<app> of STM32CubeWB)
# Needs the F3 SDK 9.21, SysConfig 1.28 and TI Arm Clang 5.1.1.LTS (found through tools/frl/toolpath.py; FRL_F3_SDK, FRL_SYSCONFIG and FRL_TICLANG override)
# and the ST sources from ./fetch.sh in ST_ROOT (default: the folder fetch.sh prints). Nothing from ST is copied into the repository.
# Test options (environment, none by default; layer files only, ST's files are never changed):
#   ST_CONSOLE=1      console on the board's serial port (115200 8N1): ST's own trace, layer events, memory high-water marks every 5 s
#   FR_PB_SCRIPT=<s>  a scripted press of SW1 every <s> seconds through the application's own button callback; FR_PB2_SCRIPT=<s> the same for SW2
#   ST_DEFS="-DX=1"   extra compiler defines for ST's files and the layer (the way to pass an option to ST's headers without editing them)
#   ST_SC_HEAP=<n>    FreeRTOS heap bytes (default on the CC2340R5: 0x3200, TI's example has 0x4D50; on the CC2755P10 TI's value)
#   ST_STACK_WORDS=<n> words of the ST task's stack (default 480 on the CC2340R5, 768 on the CC2755P10)
# Builds only: the result is a .hex for the board agent's plan in README.md.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/../../.." && pwd)"
export BOARD=${1:?board: cc2340r5 or cc2755p10}; APP=${2:?app: p2pServer, HeartRate ...}
ST_ROOT=${ST_ROOT:?set ST_ROOT to the folder ./fetch.sh filled}
OUT=${OUT:-$ST_ROOT/build-$BOARD-$APP}
TP="$REPO/tools/frl/toolpath.py"
SDK=${SDK:-$(python3 "$TP" f3_sdk --path)}
SYSCFG=${SYSCFG:-$(python3 "$TP" sysconfig --version 1.28.0)}
CLANG=${CLANG:-$(python3 "$TP" ticlang --path --version 5.1.1)}
case $BOARD in
  cc2340r5)  LP=LP_EM_CC2340R5 ;;
  cc2755p10) LP=LP_EM_CC2755P10 ;;
  *) echo "unknown board $BOARD"; exit 2 ;;
esac
EX=$SDK/examples/rtos/$LP/ble/basic_ble
CUBE=$ST_ROOT/STM32CubeWB; WP=$ST_ROOT/wpan-wb
P=$CUBE/Projects/P-NUCLEO-WB55.Nucleo/Applications/BLE/BLE_$APP
[ -d "$P" ] || { echo "no $P: run $HERE/fetch.sh $ST_ROOT first"; exit 2; }

# 1. forwarder headers for ST header names the application includes (stm32wbxx_hal.h and the like)
rm -rf "$OUT"; mkdir -p "$OUT"
python3 "$HERE/wb_fwd_headers.py" "$OUT/fwd" "$P" "$WP/ble" "$WP/interface" "$WP/utilities" "$CUBE/Utilities/sequencer" "$CUBE/Utilities/lpm" >/dev/null
# 2. which ST files: the application's own (not the chip-specific ones the layer replaces), ST's BLE middleware it uses
APPSRC=$(ls "$P"/Core/Src/*.c "$P"/STM32_WPAN/App/*.c | grep -vE '/(main|stm32wbxx_it|stm32wbxx_hal_msp|system_stm32wbxx|hw_uart|hw_timerserver|stm32_lpm_if)\.c$')
SVC=$(python3 - "$P" "$WP/ble/svc" <<'PY'
import glob, os, re, sys
p, svc = sys.argv[1:3]
app = "\n".join(open(f, errors="replace").read() for f in glob.glob(p + "/**/*.[ch]", recursive=True))
seen = []
for f in sorted(glob.glob(svc + "/Src/*.c")):
    if f.endswith("svc_ctl.c"): continue
    names = re.findall(r"^(?:[A-Za-z_][\w \*]*?)\b([A-Za-z_]\w+)\s*\([^;{]*\)\s*\{?\s*$", open(f, errors="replace").read(), re.M)
    pub = [n for n in names if n[0].isupper() and "_" in n]
    if any(re.search(r"\b" + re.escape(n) + r"\b", app) for n in pub): seen.append(f)
print(" ".join(seen))
PY
)
MID="$WP/ble/svc/Src/svc_ctl.c $SVC $(ls $WP/ble/core/auto/ble_*.c) $WP/ble/core/template/osal.c \
 $WP/interface/patterns/ble_thread/tl/hci_tl.c $WP/interface/patterns/ble_thread/tl/hci_tl_if.c $WP/interface/patterns/ble_thread/tl/shci_tl.c \
 $WP/interface/patterns/ble_thread/tl/shci_tl_if.c $WP/interface/patterns/ble_thread/shci/shci.c \
 $WP/utilities/stm_list.c $WP/utilities/stm_queue.c $CUBE/Utilities/sequencer/stm32_seq.c $CUBE/Utilities/lpm/tiny_lpm/stm32_lpm.c"
STFILES="$APPSRC $MID"
LAYERC="$HERE/st_tl.c $HERE/st_hal.c $HERE/st_main.c $HERE/st_dbgtrace.c $HERE/st_test.c"
# 3. a copy of TI's example, patched
cp -R "$EX" "$OUT/proj"; chmod -R u+w "$OUT/proj"
python3 - "$OUT/proj" "$HERE" <<'PY'
import os, re, sys
d, here = sys.argv[1:3]
# the example's two buttons become the layer's (names the example's menu does not open); LEDs stay
p = d + "/freertos/basic_ble.syscfg"; s = open(p).read()
s = s.replace('"CONFIG_BUTTON_0"', '"CONFIG_ST_BTN1"').replace('"CONFIG_BUTTON_1"', '"CONFIG_ST_BTN2"')
open(p, "w").write(s)
# app_main: the layer's start replaces TI's example profiles, advertising and pairing
p = d + "/app/app_main.c"; s = open(p).read()
a = s.index("#if defined( HOST_CONFIG ) && ( HOST_CONFIG & ( PERIPHERAL_CFG | CENTRAL_CFG ) )\n    status = DevInfo_start();")
b = s.index("void appMain(void)")
s = s[:a] + "    /* Fox Red Labs: an ST application runs here; st_vctrl.c is its radio core */\n    (void)status;\n    StApp_start();\n}\n\n" + s[b:]
s = s.replace("void criticalErrorHandler", "void StApp_start(void);\nvoid criticalErrorHandler", 1)
s = s.replace(".taskStackSize = 1024,", ".taskStackSize = 1280,", 1)   # the layer runs ST's commands and events in this task
open(p, "w").write(s)
# ST's own named RAM sections (PLACE_IN_SECTION in its middleware and in app_entry.c): the mailbox buffers (MB_MEM1, MB_MEM2) and the transport
# layers' driver contexts (BLE_DRIVER_CONTEXT, SYSTEM_DRIVER_CONTEXT). TI's linker file does not know them and puts them in flash, where the
# start-up code's first write to one is a hard fault (the first run of this layer on the board).
import glob
ST_SECTIONS = "".join("    %-22s:   > SRAM\n" % (n,) for n in ("MB_MEM1", "MB_MEM2", "BLE_DRIVER_CONTEXT", "SYSTEM_DRIVER_CONTEXT"))
for p in glob.glob(d + "/freertos/ticlang/*.cmd"):
    s = open(p).read()
    if "MB_MEM1" not in s and "    .bss            :   > SRAM\n" in s:
        open(p, "w").write(s.replace("    .bss            :   > SRAM\n", "    .bss            :   > SRAM\n" + ST_SECTIONS, 1))
# FreeRTOS heap (SysConfig): ST_SC_HEAP=<bytes> replaces TI's example value
h = os.environ.get("ST_SC_HEAP") or ("0x3200" if os.environ.get("BOARD") == "cc2340r5" else None)   # CC2340R5: 12,800 bytes; run-time peak of ST's p2pServer measured at 12,000 (11.7 kB, README)
if h:
    p = d + "/freertos/basic_ble.syscfg"; s = open(p).read()
    import re as _re
    s = _re.sub(r"var heapSize = 0x[0-9A-Fa-f]+;", "var heapSize = %s;" % h, s); open(p, "w").write(s)
PY
MK="$OUT/proj/freertos/ticlang/makefile"
STACKW=${ST_STACK_WORDS:-480}; [ "$BOARD" = cc2755p10 ] && STACKW=768        # words of the sequencer task stack: the CC2340R5 has 36 kB of RAM in all
python3 - "$MK" "$HERE" "$OUT" "$P" "$WP" "$CUBE" "$ST_ROOT" "$STFILES" "$LAYERC" "$STACKW" <<'PY'
import os, sys
mk, here, out, p, wp, cube, root, stfiles, layerc, stackw = sys.argv[1:11]
s = open(mk).read()
objs, rules = [], []
inc = " ".join(f"-I{x}" for x in [
    f"{out}/fwd", f"{here}/include", here, f"{p}/Core/Inc", f"{p}/STM32_WPAN/App", wp, f"{wp}/ble", f"{wp}/ble/core", f"{wp}/ble/core/auto", f"{wp}/ble/core/template",
    f"{wp}/ble/svc/Inc", f"{wp}/ble/svc/Src", f"{wp}/interface/patterns/ble_thread", f"{wp}/interface/patterns/ble_thread/tl", f"{wp}/interface/patterns/ble_thread/shci",
    f"{wp}/utilities", f"{cube}/Utilities/sequencer", f"{cube}/Utilities/lpm/tiny_lpm"])
import os as _os
opt = ""
if _os.environ.get("ST_CONSOLE"): opt += " -DST_CONSOLE" + (" -DST_LED_DOUT=0x40023200u" if _os.environ.get("BOARD") == "cc2340r5" else "")
if _os.environ.get("FR_PB2_SCRIPT"): opt += " -DFR_PB2_SCRIPT=" + _os.environ["FR_PB2_SCRIPT"]
if _os.environ.get("FR_PB_SCRIPT"): opt += " -DFR_PB_SCRIPT=" + _os.environ["FR_PB_SCRIPT"]
opt += " " + _os.environ.get("ST_DEFS", "")
stcf = f"{opt} -include {here}/stm32wb_tiport.h {inc} -DUSE_HAL_DRIVER -DSTM32WB55xx -DST_APP_STACK_WORDS={stackw} -Wno-everything"
def add(src, flags):
    if src.endswith("/app_entry.c") and "/STM32CubeWB/" in src:      # ST's file compiled through the layer's wrapper (st_app_entry_wrap.c): a smaller mailbox pool
        flags = flags + f" '-DST_APP_ENTRY_C=\"{src}\"' -DST_EVT_QUEUE_LENGTH=1"
        src = f"{here}/st_app_entry_wrap.c"
    n = "st_" + os.path.basename(src)[:-2]
    objs.append(n + ".obj")
    rules.append(f"{n}.obj: {src} $(SYSCFG_H_FILES)\n\t@ echo Building $@\n\t$(V) $(CC) {flags} $(CFLAGS) -c $< -o $@\n")
for f in stfiles.split(): add(f, stcf)
for f in layerc.split(): add(f, stcf)
add(f"{here}/st_vctrl.c", f"-I{here}{opt}")
s = s.replace("OBJECTS = ", "OBJECTS = " + " ".join(objs) + " ", 1)
i = s.index("app_app_main.obj:")
s = s[:i] + "\n".join(rules) + "\n" + s[i:]
open(mk, "w").write(s)
PY
cd "$OUT/proj/freertos/ticlang"
make -j4 SIMPLELINK_LOWPOWER_F3_SDK_INSTALL_DIR="$SDK" SYSCONFIG_TOOL="$SYSCFG" TICLANG_ARMCOMPILER="$CLANG" 2>&1 | tee "$OUT/make.log" | grep -E "error|Error|undefined|warning: .*(multiple|duplicate)" | head -40 || true
test -f basic_ble.hex || { echo "BUILD FAILED, see $OUT/make.log"; exit 1; }
grep -A8 "MEMORY CONFIGURATION" basic_ble.map | grep -E " FLASH | SRAM "
cp basic_ble.hex "$OUT/st_${APP}_${BOARD}.hex"; cp basic_ble.map "$OUT/st_${APP}_${BOARD}.map"; cp basic_ble.out "$OUT/st_${APP}_${BOARD}.out"
CH=0; for r in "$CUBE" "$WP"; do CH=$((CH + $(git -C "$r" diff --numstat | awk '{a+=$1+$2} END{print a+0}') + $(git -C "$r" status --porcelain | wc -l))); done
echo "lines changed in ST's files (git diff of the two clones, plus files added or removed): $CH"
echo "built: $OUT/st_${APP}_${BOARD}.hex"
