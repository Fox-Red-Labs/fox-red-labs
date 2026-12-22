#!/bin/bash
# Approach image for the IWRL6432BOOST: TI's presence demo (MMWAVE-L-SDK 05.05.04.02) that starts its radar chirp by itself at power-up
# and raises one output pin while a person is near and coming toward the radar (approach.c). No radio. Never flashes.
# Also makes the flashable boot image (approach.appimage) with TI's image tools in Docker, as portability/radar-family/build/ does.
# Usage: build.sh [work dir]   (default: out/iwrl6432boost/approach under the repo, which git ignores)
# Radar config: door.cfg next to this script, the one that ran at the door (the image is byte for byte the one written on 2026-11-29).
# APPROACH_CFG=sdk takes the SDK's own TrackingClassification_HighBw_4Ant.cfg (baudRate line out, lowPowerCfg 0); it is not a door sensor.
# APPROACH_CFG=<file> uses your file as it is. APPROACH_QUIET=1 leaves out the console lines.
# TI's files are copied and patched in the work dir; nothing under ~/ti or iwrl6432boost/ changes.
set -e
HERE=$(cd "$(dirname "$0")" && pwd); REPO=$(cd "$HERE/../../../.." && pwd)
B=${MMWAVE_L_SDK:-$HOME/ti/mmwave_l_sdk_05_05_04_02}
W="${1:-$REPO/out/iwrl6432boost/approach}"; DEMO=motion_and_presence_detection
[ -d "$B/examples/mmw_demo/$DEMO" ] || { echo "MMWAVE-L-SDK 05.05.04.02 not found at $B (set MMWAVE_L_SDK)"; exit 2; }
SDKCFG="$B/examples/mmw_demo/$DEMO/profiles/xwrL64xx-evm/TrackingClassification_HighBw_4Ant.cfg"
case "${APPROACH_CFG:-}" in sdk) CFG="$SDKCFG"; export APPROACH_SDK_CFG=1;; "") CFG="$HERE/door.cfg";; *) CFG="$APPROACH_CFG";; esac
[ -f "$CFG" ] || { echo "radar config not found: $CFG. Set APPROACH_CFG=<a radar CLI config file> (see boards/iwrl6432boost/README.md, section Build)"; exit 2; }
rm -rf "$W/$DEMO"; mkdir -p "$W"; cp -R "$B/examples/mmw_demo/$DEMO" "$W/$DEMO"
D="$W/$DEMO/xwrL64xx-evm/m4fss0-0_freertos"; S="$W/$DEMO/source"
cp "$HERE/approach.c" "$HERE/approach.h" "$HERE/approach_glue.c" "$S/"
export APPROACH_QUIET
python3 - "$D" "$S" "$CFG" <<'PY'
import sys, re, os
d, s, cfg = sys.argv[1:]
def sub(path, pairs):
    x = open(path).read()
    for a, b in pairs:
        assert a in x, (path, a)
        x = x.replace(a, b, 1)
    open(path, "w").write(x)
# --- SysConfig: the demo's own (INA, I2C, the LED pad as an output); only the quick start is added
sub(d + "/example.syscfg", [('hwa1.$name = "CONFIG_HWA0";', 'hwa1.$name = "CONFIG_HWA0";\nmpd_demo1.QUICK_START = "1";')])
# --- the demo's own LED writes go: the LED pad is the approach output now, and only approach_glue.c drives it
n = 0
for rel in ("motion_detect.c", "mmw_cli.c", "utils/mmw_demo_utils.c", "dpc/dpc.c", "power_management/power_management.c"):
    y = open(s + "/" + rel).read()
    y, k = re.subn(r"GPIO_pinWrite(High|Low)\(gpioBaseAddrLed, ?pinNumLed\);", "/* approach: the LED pad is the approach output */;", y)
    n += k
    open(s + "/" + rel, "w").write(y)
assert n >= 8, n
# --- the pin goes low before it becomes an output, so it never shows a high level; one call a frame; the task state starts after the CLI
sub(s + "/motion_detect.c", [
    ("    GPIO_setDirMode(gpioBaseAddrLed, pinNumLed, GPIO_LED_DIR);", "    GPIO_pinWriteLow(gpioBaseAddrLed, pinNumLed);\n    GPIO_setDirMode(gpioBaseAddrLed, pinNumLed, GPIO_LED_DIR);"),
    ("        header.numDetectedObj = result->numObjOut;\n", "        header.numDetectedObj = result->numObjOut;\n        { extern void approach_frame(uint32_t, const void *, uint32_t); approach_frame(gMmwMssMCB.stats.frameStartIntCounter, result->objOut, result->numObjOut); }\n"),
    ("    CLI_init(CLI_TASK_PRIORITY);\n", "    CLI_init(CLI_TASK_PRIORITY);\n    { extern void approach_start(void); approach_start(); }\n")])
# --- the built-in config is the radar configuration file
lines = [l.strip() for l in open(cfg) if l.strip() and not l.startswith("%") and not l.startswith("sensorStop")]
if os.environ.get("APPROACH_SDK_CFG"):
    # the SDK's file as shipped moves the console to 1,250,000 baud and sleeps between frames; this image keeps 115200 and stays awake
    assert any(l.startswith("baudRate") for l in lines) and "lowPowerCfg 1" in lines, "the SDK config is not the one this script expects"
    lines = ["lowPowerCfg 0" if l.startswith("lowPowerCfg") else l for l in lines if not l.startswith("baudRate")]
    assert any(l.startswith("frameCfg") and l.split()[5] == "100" for l in lines), "frame period is not 100 ms"
y = open(s + "/mmw_cli.c").read()
a = y.index("char* radarCmdString[MAX_RADAR_CMD] ="); b = y.index("};", a) + 2
y = y[:a] + "char* radarCmdString[MAX_RADAR_CMD] =\n{\n" + ",\n".join('"%s \\r\\n"' % l for l in lines) + "\n};" + y[b:]
open(s + "/mmw_cli.c", "w").write(y)
sub(s + "/mmw_cli.h", [("#define MAX_RADAR_CMD 20", "#define MAX_RADAR_CMD %d" % len(lines))])
# --- makefile: our two sources
m = d + "/ti-arm-clang/makefile"; y = open(m).read()
assert "FILES_common := \\\n" in y
y = y.replace("FILES_common := \\\n", "FILES_common := \\\n\tapproach.c \\\n\tapproach_glue.c \\\n", 1)
if os.environ.get("APPROACH_QUIET"):
    y = y.replace("DEFINES_common := \\\n", "DEFINES_common := \\\n\t-DAPPROACH_QUIET \\\n", 1)
open(m, "w").write(y)
print("config lines:", len(lines))
PY
cd "$D/ti-arm-clang"
N=$(grep -m1 '^OUTNAME' makefile | sed 's/.*:=//;s/\$(PROFILE)/release/' | tr -d ' ')
# Tools: found the way frl finds them (tools/frl/toolpath.py); FRL_TICLANG, FRL_SYSCONFIG and CCS_PATH override.
# The image written on 2026-11-29 was built with TI Arm Clang 4.0.4.LTS and SysConfig 1.28.0; another version builds but is not byte-identical.
CGT=$(python3 "$REPO/tools/frl/toolpath.py" ticlang --path --version 4.0.4.LTS) || exit 2
SYSCFG=$(dirname "$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)") || exit 2
XDS=$(python3 "$REPO/tools/frl/toolpath.py" xdsdfu --optional)
CCS="${CCS_PATH:-${XDS%/ccs_base/*}}"
make -j8 "$N" MCU_PLUS_SDK_PATH="$B" PROFILE=release TOOLS_PATH="$HOME/ti" CCS_PATH="$CCS" \
  CGT_TI_ARM_CLANG_PATH="$CGT" SYSCFG_PATH="$SYSCFG" \
  "MKDIR=mkdir -p" "RMDIR=rm -rf" "RM=rm -f" COPY=cp CAT=cat TOUCH=touch > "$W/approach.build.log" 2>&1 || { grep -E "error|Error|undefined" "$W/approach.build.log" | sort -u | head -30; exit 1; }
cp "$N" "$W/approach.out"
ls -l "$W/approach.out"; "$CGT/bin/tiarmsize" "$W/approach.out"
# Boot image: out2rprc (.NET) in arm64 Debian, then the x86-64 image tools in amd64 Debian (the same two scripts the radar family build uses).
# Needs Docker running. The scripts work on every *.release.out under the work dir, so only this build's folder is mounted.
command -v docker >/dev/null && docker ps >/dev/null 2>&1 || { echo "no running Docker: the .out is built, the appimage is not"; exit 3; }
R="$REPO/portability/radar-family/build"
docker run --rm --platform linux/arm64 -v "$B":/sdk:ro -v "$W/$DEMO":/work -v "$R/rprc.sh":/run.sh:ro debian:bookworm-slim bash /run.sh
docker run --rm --platform linux/amd64 -v "$B":/sdk:ro -v "$W/$DEMO":/work -v "$R/appimage.sh":/run.sh:ro debian:bookworm-slim bash /run.sh
cp "$D/ti-arm-clang/${N%.out}.appimage" "$W/approach.appimage"
ls -l "$W/approach.appimage"
