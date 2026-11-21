#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# ESP-IDF's unmodified http_request example on the LP-EM-CC35X1, build only: the shim in this folder plus a patched copy of
# TI's mqtt_client demo that calls app_main() once the board has an address.
#   HOME_SSID="<network name>" WIFI_ENV=<file with WIFI_PASSWORD=...> ./build.sh
# Run from the repository top. Does not flash.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; TOP="$(cd "$HERE/../.." && pwd)"; RUN="$TOP/out/cc35x1/esp-idf-shim"
SDK=/Applications/ti/simplelink_wifi_sdk_10_20_00_39; TB=/Applications/ti/simplelink_wifi_toolbox_macos_4_3_23
SYSCFG=/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh; CGT=/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS
SSID="${HOME_SSID:-Example_SSID}"; PASS="Example_PASS"
[ -z "${WIFI_ENV:-}" ] || PASS="$(grep '^WIFI_PASSWORD=' "$WIFI_ENV" | head -1 | cut -d= -f2- | tr -d "\"'")"
rm -rf "$RUN"; mkdir -p "$RUN"; C="$RUN/m"; cp -R "$SDK/examples/rtos/LP_EM_CC35X1/demos/mqtt_client" "$C"
python3 - "$C" "$HERE" "$SSID" "$PASS" <<'PY'
import sys
C, H, ssid, pw = sys.argv[1:5]
def edit(p, f):
    t = open(C + '/' + p).read(); t = f(t); open(C + '/' + p, 'w').write(t)
def need(t, s):
    if s not in t: raise SystemExit('patch point missing: ' + s[:60])
    return t
edit('wifi_settings.h', lambda t: need(t, '"Example_SSID"').replace('"Example_SSID"', '"%s"' % ssid).replace('"Example_PASS"', '"%s"' % pw))
def app(t):
    a = '    UART_PRINT("Connected to AP. Starting MQTT...\\r\\n");'
    need(t, a)
    t = t.replace(a, '    UART_PRINT("Connected to AP. Starting app_main...\\r\\n");\n    app_main();\n' + a)
    return t.replace('static ip4addr_t gIp4Addr', 'extern void app_main(void);\nstatic ip4addr_t gIp4Addr', 1)
edit('mqtt_client_app.c', app)
def mk(t):
    need(t, 'freertos_main_freertos.obj $(patsubst')
    t = t.replace('freertos_main_freertos.obj $(patsubst', 'freertos_main_freertos.obj esp_shim.obj http_request_example_main.obj $(patsubst', 1)
    t = t.replace('CFLAGS += -I../.. \\', 'CFLAGS += -I../.. -I%s/include \\' % H, 1)
    rules = ''.join('\n%s.obj: %s\n\t@ echo Building $@\n\t$(V) $(CC) $(CFLAGS) -c $< -o $@\n' % (n, p) for n, p in
                    [('esp_shim', H + '/esp_shim.c'), ('http_request_example_main', H + '/example/http_request_example_main.c')])
    i = t.index('button_if.obj:')
    return t[:i] + rules.lstrip('\n') + '\n' + t[i:]
edit('freertos/ticlang/makefile', mk)
PY
make -C "$C/freertos/ticlang" SIMPLELINK_WIFI_SDK_INSTALL_DIR="$SDK" SIMPLELINK_WIFI_TOOLBOX_INSTALL_DIR="$TB" SYSCONFIG_TOOL="$SYSCFG" TICLANG_ARMCOMPILER="$CGT" GCC_ARMCOMPILER= > "$RUN/b.log" 2>&1 \
 && echo "ok: $C/freertos/ticlang/mqtt_client.out" || { echo FAILED; grep -m12 -i "error" "$RUN/b.log"; exit 1; }
