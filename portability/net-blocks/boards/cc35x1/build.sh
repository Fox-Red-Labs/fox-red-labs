#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Network building blocks on the LP-EM-CC35X1, build only: a patched copy of TI's mqtt_client demo (it already joins a Wi-Fi
# network and gets an address) that runs netblocks_app.c instead of MQTT.
#   HOME_SSID="<network name>" WIFI_ENV=<file with WIFI_PASSWORD=...> SERVER_IP=<computer's address> ./build.sh
# Run from the repository top. The network name, password and a throwaway test CA go into the copy under out/ only.
# Does not flash: use tools/frl for that, after a backup, with a held probe lock (a write erases the chip).
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; TOP="$(cd "$HERE/../../../.." && pwd)"; NBD="$TOP/portability/net-blocks"
RUN="$TOP/out/cc35x1/net-blocks"
SDK=/Applications/ti/simplelink_wifi_sdk_10_20_00_39; TB=/Applications/ti/simplelink_wifi_toolbox_macos_4_3_23
SYSCFG=/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh; CGT=/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS
SSID="${HOME_SSID:-Example_SSID}"; PASS="Example_PASS"; SERVER_IP="${SERVER_IP:-192.0.2.10}"
[ -z "${WIFI_ENV:-}" ] || PASS="$(grep '^WIFI_PASSWORD=' "$WIFI_ENV" | head -1 | cut -d= -f2- | tr -d "\"'")"
rm -rf "$RUN"; mkdir -p "$RUN"; C="$RUN/m"; cp -R "$SDK/examples/rtos/LP_EM_CC35X1/demos/mqtt_client" "$C"
cp "$HERE/netblocks_app.c" "$C/netblocks_app.c"
# throwaway CA and server certificates (kept in out/certs, never in the repo); the board trusts only this CA
"$NBD/server/make_certs.sh" "$RUN/certs" >/dev/null
python3 - "$RUN/certs/ca.pem" "$C/nb_certs.h" <<'PY'
import sys
pem = open(sys.argv[1]).read()
open(sys.argv[2], 'w').write('static const char NB_CA_PEM[] =\n' + ''.join('"%s\\n"\n' % l for l in pem.splitlines()) + ';\n')
PY
python3 - "$C" "$NBD" "$SSID" "$PASS" "$SERVER_IP" <<'PY'
import os, sys
C, NBD, ssid, pw, ip = sys.argv[1:6]
def edit(p, f):
    t = open(C + '/' + p).read(); t = f(t); open(C + '/' + p, 'w').write(t)
def need(t, s):
    if s not in t: raise SystemExit('patch point missing: ' + s[:60])
    return t
edit('wifi_settings.h', lambda t: need(t, '"Example_SSID"').replace('"Example_SSID"', '"%s"' % ssid).replace('"Example_PASS"', '"%s"' % pw))
def app(t):
    a = '    UART_PRINT("Connected to AP. Starting MQTT...\\r\\n");'
    need(t, a)
    t = t.replace(a, '    UART_PRINT("Connected to AP. Starting the network blocks...\\r\\n");\n    netblocks_run((uint32_t)gIp4Addr);\n' + a)
    t = t.replace('static ip4addr_t gIp4Addr', 'extern void netblocks_run(uint32_t ip4);\nstatic ip4addr_t gIp4Addr', 1)
    # the demo's sensor probe blocks at its first I2C transfer on the board as found 2026-12-05 (cause not found); the blocks need no sensor
    return t.replace('I2C_transfer(i2c, &i2cTransaction)', '0') if os.environ.get('NB_SKIP_I2C') else t
edit('mqtt_client_app.c', app)
def mk(t):
    need(t, 'freertos_main_freertos.obj $(patsubst')
    t = t.replace('freertos_main_freertos.obj $(patsubst', 'freertos_main_freertos.obj netblocks_app.obj nb_core.obj $(patsubst', 1)
    defs = '-DNB_SERVER_IP=\\"%s\\" -DNB_DNS_NAME=\\"%s\\" -DNB_HTTP_PORT=8080 -DNB_HTTPS_PORT=8443 -DNB_BADTLS_PORT=8444 -DNB_SNTP_PORT=12300' % (ip, ip)
    t = t.replace('CFLAGS += -I../.. \\', 'CFLAGS += -I../.. -I%s %s \\' % (NBD, defs), 1)
    rules = ''.join('\n%s.obj: %s\n\t@ echo Building $@\n\t$(V) $(CC) $(CFLAGS) -c $< -o $@\n' % (n, p) for n, p in
                    [('netblocks_app', '../../netblocks_app.c'), ('nb_core', NBD + '/nb_core.c')])
    i = t.index('button_if.obj:')
    return t[:i] + rules.lstrip('\n') + '\n' + t[i:]
edit('freertos/ticlang/makefile', mk)
PY
make -C "$C/freertos/ticlang" SIMPLELINK_WIFI_SDK_INSTALL_DIR="$SDK" SIMPLELINK_WIFI_TOOLBOX_INSTALL_DIR="$TB" SYSCONFIG_TOOL="$SYSCFG" TICLANG_ARMCOMPILER="$CGT" GCC_ARMCOMPILER= > "$RUN/b.log" 2>&1 \
 && echo "ok: $C/freertos/ticlang/mqtt_client.out" || { echo FAILED; grep -m12 -i "error" "$RUN/b.log"; exit 1; }
grep -A12 "MEMORY CONFIGURATION" "$C/freertos/ticlang/mqtt_client.map" | grep -E "FLASH|RAM"
