#!/bin/bash
# Build Mongoose 7.24 on TI's lwIP CPSW example for the LP-AM243 (R5F core 0, FreeRTOS, RAM image). BUILD ONLY: no probe is touched.
#   ports/mongoose-am243/build.sh [mongoose|baseline]   -> out/<name>/<name>.out, .map, size.txt
#   mongoose: the example plus Mongoose (dashboard, REST, MQTT client); baseline: the example as the SDK ships it (plus the PHY revision match).
# Env: MQTT_URL (default mqtt://127.0.0.1:1883, set to the broker's address), HEAP (bytes of C heap, default 400000),
#      MSRAM_LEN (hex, OCSRAM given to core 0, default 0x150000), OPT (default -Os), SDK / CG / SYSCFG as in ports/threadx-am243/build.sh.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
NAME="${1:-mongoose}"; MG="$REPO/third-party/mongoose"
OPT="${OPT:--Os}"; HEAP="${HEAP:-400000}"; MSRAM_LEN="${MSRAM_LEN:-0x150000}"; MQTT_URL="${MQTT_URL:-mqtt://127.0.0.1:1883}"
TP="$REPO/tools/frl/toolpath.py"
SDK="${SDK:-${FRL_AM243_SDK:-}}"
if [ -z "$SDK" ]; then for r in "${FRL_TI_ROOT:-}" "$HOME/ti" /Applications/ti; do [ -n "$r" ] && [ -d "$r/mcu_plus_sdk_am243x_12_01_00_33" ] && { SDK="$r/mcu_plus_sdk_am243x_12_01_00_33"; break; }; done; fi
[ -d "$SDK" ] || { echo "MCU+ SDK for AM243x 12.01.00.33 not found: install it in the SDK install folder or set FRL_AM243_SDK"; exit 2; }
CG="${CG:-$(python3 "$TP" ticlang --path --version 4.0.4)}" || exit 2
if [ -z "${SYSCFG:-}" ]; then SYSCFG_CLI="$(python3 "$TP" sysconfig --version 1.27.0)" || exit 2; SYSCFG="$(dirname "$SYSCFG_CLI")"; fi
EX="$SDK/source/networking/enet/core/examples/lwip/enet_lwip_cpsw"
OUT="${OUT:-$HERE/out}"; B="$OUT/$NAME"; G="$B/gen"; mkdir -p "$B/o"; rm -rf "$G"; mkdir -p "$G"
# SysConfig: the example's own file; for the Mongoose image the C heap (FreeRTOS heap_3 is the C library heap) is made larger
cp "$EX/am243x-lp/r5fss0-0_freertos/example.syscfg" "$B/example.syscfg"
[ "$NAME" = mongoose ] && sed -i.bak -E "s/^general1.heap_size( *)= *[0-9]+;/general1.heap_size\1= $HEAP;/" "$B/example.syscfg"
"$SYSCFG/sysconfig_cli.sh" --product "$SDK/.metadata/product.json" --context r5fss0-0 --part ALX --package ALX --output "$G" "$B/example.syscfg" > "$G/sysconfig.log" 2>&1 \
  || { echo "SYSCONFIG FAILED"; tail -5 "$G/sysconfig.log"; exit 1; }
sed -E "s/(MSRAM +: ORIGIN = 0x70080000 , LENGTH = )0x[0-9A-Fa-f]+/\1$MSRAM_LEN/" "$G/linker.cmd" > "$B/linker.cmd"
CF=(-mcpu=cortex-r5 -mfloat-abi=hard -mfpu=vfpv3-d16 -mthumb -g "$OPT" -ffunction-sections -fdata-sections -w)
DEF=(-DFRL_NO_EXTRA_NAMES -DSOC_AM243X -DENET_ENABLE_PER_CPSW=1 -DOS_FREERTOS)
INC=()
for d in "$CG/include/c" "$SDK/source" "$SDK/source/board/ethphy/enet/rtos_drivers/include" "$SDK/source/board/ethphy/port" \
  "$SDK/source/kernel/freertos/FreeRTOS-Kernel/include" "$SDK/source/kernel/freertos/portable/TI_ARM_CLANG/ARM_CR5F" "$SDK/source/kernel/freertos/config/am243x/r5f" \
  "$SDK/source/networking/enet" "$SDK/source/networking/enet/core/utils/include" "$SDK/source/networking/enet/core/utils/V3" "$SDK/source/networking/enet/core" \
  "$SDK/source/networking/enet/core/include" "$SDK/source/networking/enet/core/include/phy" "$SDK/source/networking/enet/core/include/core" \
  "$SDK/source/networking/enet/soc/k3/am64x_am243x" "$SDK/source/networking/enet/hw_include" "$SDK/source/networking/enet/hw_include/mdio/V4" \
  "$SDK/source/networking/lwip/lwip-stack/src/include" "$SDK/source/networking/lwip/lwip-port/include" "$SDK/source/networking/lwip/lwip-port/freertos/include" \
  "$SDK/source/networking/enet/core/lwipif/inc" "$SDK/source/networking/lwip/lwip-stack/contrib" "$SDK/source/networking/lwip/lwip-config/am243x" \
  "$SDK/source/sdl" "$SDK/source/sdl/vtm/v0" "$SDK/source/sdl/vtm/v0/soc/am243x" "$SDK/source/sdl/include" "$SDK/source/sdl/include/am64x_am243x" \
  "$EX/extPhyMgmt" "$G"; do INC+=("-I$d"); done
echo "$MQTT_URL" > "$B/mqtt_url.txt"
cd "$B"; : > build.log; ok=1; OBJS=()
cc1() { o="$1"; shift; OBJS+=("o/$o.obj"); echo "tiarmclang $*" >> build.log; "$CG/bin/tiarmclang" -c "${CF[@]}" "${DEF[@]}" "${INC[@]}" "$@" -o "o/$o.obj" >> build.log 2>&1 || { ok=0; echo "FAILED: $o"; }; }
for f in ti_drivers_config ti_drivers_open_close ti_board_config ti_board_open_close ti_dpl_config ti_pinmux_config ti_power_clock_config ti_enet_config ti_enet_dma_init ti_enet_init ti_enet_open_close ti_enet_soc ti_enet_lwipif; do cc1 $f "$G/$f.c"; done
for f in test_enet test_enet_cpsw udp_iperf; do cc1 $f "$EX/$f.c"; done
cc1 sdk_main "$EX/am243x-lp/r5fss0-0_freertos/main.c"
if [ "$NAME" = mongoose ]; then
  cc1 test -include "$HERE/board/frl_app.h" -DLWIP_APP_INIT=frl_app_init "$EX/test.c"
else
  cc1 test "$EX/test.c"
fi
for f in enetextphy enetextphy_phymdio_dflt dp83867 generic_phy; do cc1 $f "$EX/extPhyMgmt/$f.c"; done
# The example's DP83869 driver matches PHY silicon revision 1 only; this board's PHYs are revision 3 (am243x/FAQ.md). Same match as the board library's driver.
mkdir -p "$B/patched"
sed 's/(version->revision == DP83869_REV))/((version->revision == DP83869_REV) || (version->revision == 0x03U)))/' "$EX/extPhyMgmt/dp83869.c" > "$B/patched/dp83869.c"
grep -q "version->revision == 0x03U" "$B/patched/dp83869.c" || { echo "PHY revision patch did not apply"; exit 1; }
cc1 dp83869 -iquote "$EX/extPhyMgmt" "$B/patched/dp83869.c"
EXTRA_LIBS=()
if [ "$NAME" = mongoose ]; then
  # Dashboard page packed (gzip, script inlined) into a C file by Mongoose's own tool
  mkdir -p "$B/web"; cp "$HERE/board/dashboard.html" "$B/web/dashboard.html"; cp "$MG/resources/dashboard.js" "$B/web/dashboard.js"
  (cd "$B/web" && node "$MG/resources/html2c.js" dashboard.html -o "$B/file_data.c") > "$B/html2c.log" 2>&1 || { echo "html2c FAILED"; tail -3 "$B/html2c.log"; exit 1; }
  MGF=(-I"$HERE/board" -I"$HERE/board/stub" -I"$MG" -DMQTT_URL="\"$MQTT_URL\"")
  cc1 mongoose "${MGF[@]}" "$MG/mongoose.c"
  cc1 file_data "${MGF[@]}" "$B/file_data.c"
  cc1 frl_app "${MGF[@]}" "$HERE/board/frl_app.c"
  EXTRA_LIBS=(-lsdl.am243x.r5f.ti-arm-clang.freertos.release.lib)
fi
if [ $ok = 1 ]; then
  LP=("-Wl,-i$G" "-Wl,-i$SDK/source/kernel/freertos/lib" "-Wl,-i$SDK/source/drivers/lib" "-Wl,-i$SDK/source/board/lib" "-Wl,-i$SDK/source/networking/enet/lib" "-Wl,-i$SDK/source/networking/lwip/lib" "-Wl,-i$SDK/source/sdl/lib" "-Wl,-i$CG/lib")
  LIBS=("-lfreertos.am243x.r5f.ti-arm-clang.release.lib" "-ldrivers.am243x.r5f.ti-arm-clang.freertos.release.lib" "-lenet-cpsw.am243x.r5f.ti-arm-clang.freertos.release.lib" "-llwipif-cpsw-freertos.am243x.r5f.ti-arm-clang.release.lib" "-llwip-freertos.am243x.r5f.ti-arm-clang.release.lib" "-llwip-contrib-freertos.am243x.r5f.ti-arm-clang.release.lib" "-lboard.am243x.r5f.ti-arm-clang.freertos.release.lib" ${EXTRA_LIBS[@]+"${EXTRA_LIBS[@]}"} "-llibc.a" "-llibsysbm.a")
  "$CG/bin/tiarmclang" -Wl,--diag_suppress=10063 -Wl,--ram_model -Wl,--reread_libs -Wl,--zero_init=on -Wl,--use_memset=fast -Wl,--use_memcpy=fast -Wl,--unused_section_elimination=on \
    "${LP[@]}" -Wl,-m="$B/$NAME.map" -o "$B/$NAME.out" "${OBJS[@]}" "${LIBS[@]}" "$B/linker.cmd" >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; fi
echo "am243x $NAME opt=$OPT heap=$HEAP" > size.txt
"$CG/bin/tiarmsize" -A "$NAME.out" | grep -E "^\.(text|rodata|data|bss|sysmem|stack|irqstack|fiqstack|bootdata|resetvectors|vectors|[a-z_.]+) " >> size.txt
cat size.txt; echo "built $B/$NAME.out"
