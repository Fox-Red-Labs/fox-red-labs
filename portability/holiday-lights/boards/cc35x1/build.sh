#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Holiday lights on the LP-EM-CC35X1, build only: a patched copy of TI's mqtt_client demo (it already joins a Wi-Fi network
# and gets an address) that runs the show engine, the WLED-compatible JSON API and DDP instead of MQTT.
#   HOME_SSID="<network name>" WIFI_ENV=<file with WIFI_PASSWORD=...> ./build.sh
# Run from the repository top. The network name and password go into the firmware copy under out/ only, never the repo.
# Does not flash: use tools/frl for that, and back the board up first.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; TOP="$(cd "$HERE/../../../.." && pwd)"; HL="$TOP/portability/holiday-lights"
RUN="$TOP/out/cc35x1/holiday-lights"
SDK=/Applications/ti/simplelink_wifi_sdk_10_20_00_39; TB=/Applications/ti/simplelink_wifi_toolbox_macos_4_3_23
SYSCFG=/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh; CGT=/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS
SSID="${HOME_SSID:-Example_SSID}"; PASS="Example_PASS"
[ -z "${WIFI_ENV:-}" ] || PASS="$(grep '^WIFI_PASSWORD=' "$WIFI_ENV" | head -1 | cut -d= -f2- | tr -d "\"'")"
rm -rf "$RUN"; mkdir -p "$RUN"; C="$RUN/m"; cp -R "$SDK/examples/rtos/LP_EM_CC35X1/demos/mqtt_client" "$C"
cp "$HERE/wled_app.c" "$C/wled_app.c"
python3 - "$C" "$HL" "$SSID" "$PASS" <<'PY'
import sys
C, HL, ssid, pw = sys.argv[1:5]
def edit(p, f):
    t = open(C + '/' + p).read(); t = f(t); open(C + '/' + p, 'w').write(t)
def need(t, s):
    if s not in t: raise SystemExit('patch point missing: ' + s[:60])
    return t
edit('wifi_settings.h', lambda t: need(t, '"Example_SSID"').replace('"Example_SSID"', '"%s"' % ssid).replace('"Example_PASS"', '"%s"' % pw))
# 1. hand over to the show once there is an address
def app(t):
    a = '    UART_PRINT("Connected to AP. Starting MQTT...\\r\\n");'
    need(t, a)
    t = t.replace(a, '    UART_PRINT("Connected to AP. Starting the holiday lights...\\r\\n");\n    wled_run((uint32_t)gIp4Addr);\n' + a)
    return t.replace('static ip4addr_t gIp4Addr', 'extern void wled_run(uint32_t ip4);\nstatic ip4addr_t gIp4Addr', 1)
edit('mqtt_client_app.c', app)
# 2. SPI for the pixels: the board's BoosterPack SPI (LP_SPI0, MOSI on J2 pin 15)
def cfg(t):
    need(t, 'I2C1.$name')
    add = '''const SPI = scripting.addModule("/ti/drivers/SPI", {}, false);
const SPI1 = SPI.addInstance();
SPI1.$name = "CONFIG_SPI_LED";
SPI1.mode = "Four Pin CS Active Low";
SPI1.$hardware = system.deviceData.board.components.LP_SPI0;
SPI1.defaultTxBufferValue = "0x00";

'''
    return t.replace('I2C1.$name', add + 'I2C1.$name', 1)
edit('freertos/mqtt_client.syscfg', cfg)
# 3. makefile: compile the engine and the app, with the engine's include path and the 300-pixel limit
def mk(t):
    need(t, 'freertos_main_freertos.obj $(patsubst')
    t = t.replace('freertos_main_freertos.obj $(patsubst', 'freertos_main_freertos.obj wled_app.obj hl.obj hl_wled.obj hl_ws2812.obj $(patsubst', 1)
    t = t.replace('CFLAGS += -I../.. \\', 'CFLAGS += -I../.. -I%s -DHL_MAX_PIXELS=300u \\' % HL, 1)
    rules = ''.join('\n%s.obj: %s\n\t@ echo Building $@\n\t$(V) $(CC) $(CFLAGS) -c $< -o $@\n' % (n, p) for n, p in
                    [('wled_app', '../../wled_app.c'), ('hl', HL + '/hl.c'), ('hl_wled', HL + '/hl_wled.c'), ('hl_ws2812', HL + '/hl_ws2812.c')])
    i = t.index('button_if.obj:')
    return t[:i] + rules.lstrip('\n') + '\n' + t[i:]
edit('freertos/ticlang/makefile', mk)
PY
make -C "$C/freertos/ticlang" SIMPLELINK_WIFI_SDK_INSTALL_DIR="$SDK" SIMPLELINK_WIFI_TOOLBOX_INSTALL_DIR="$TB" SYSCONFIG_TOOL="$SYSCFG" TICLANG_ARMCOMPILER="$CGT" GCC_ARMCOMPILER= > "$RUN/b.log" 2>&1 \
 && echo "ok: $C/freertos/ticlang/mqtt_client.out" || { echo FAILED; grep -m8 -i "error" "$RUN/b.log"; exit 1; }
grep -A12 "MEMORY CONFIGURATION" "$C/freertos/ticlang/mqtt_client.map" | grep -E "FLASH|RAM"   # used bytes per region
