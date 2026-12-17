#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# MQTT over TLS on the LP-EM-CC35X1, build only: a patched copy of TI's mqtt_client demo (it joins Wi-Fi and gets an address) that runs
# mqtt_tls_app.c instead of its plain-TCP MQTT step.
#   NET_PROFILE=<local file with WIFI_SSID= and WIFI_PASSWORD=> BROKER_IP=<computer's address> ports/mqtt-tls-cc35x1/build.sh
# Run from the repository top. The network name, password and the throwaway test CA go into the copy under out/ only.
# With no NET_PROFILE the image joins NO network and sends nothing (cc35x1/netprofile.sh). Use a guest or isolated network.
# Does not flash: flash.sh does that, after the checks in its header.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; TOP="$(cd "$HERE/../.." && pwd)"; NBD="$TOP/portability/net-blocks"
RUN="$TOP/out/cc35x1/mqtt-tls"
SDK=/Applications/ti/simplelink_wifi_sdk_10_20_00_39; TB=/Applications/ti/simplelink_wifi_toolbox_macos_4_3_23
SYSCFG=/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh; CGT=/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS
. "$TOP/cc35x1/netprofile.sh"; netprofile_load "$HERE" || exit 2
SSID="${NP_SSID:-Example_SSID}"; PASS="${NP_PASS:-Example_PASS}"; NO_NET=1; [ -z "$NP_SSID" ] || NO_NET=0
BROKER_IP="${BROKER_IP:-192.0.2.10}"
rm -rf "$RUN"; mkdir -p "$RUN"; C="$RUN/m"; cp -R "$SDK/examples/rtos/LP_EM_CC35X1/demos/mqtt_client" "$C"
cp "$HERE/mqtt_tls_app.c" "$C/mqtt_tls_app.c"
"$NBD/server/make_certs.sh" "$RUN/certs" >/dev/null
python3 - "$RUN/certs/ca.pem" "$C/mq_certs.h" <<'PY'
import sys
pem = open(sys.argv[1]).read()
open(sys.argv[2], 'w').write('static const char MQ_CA_PEM[] =\n' + ''.join('"%s\\n"\n' % l for l in pem.splitlines()) + ';\n')
PY
python3 - "$C" "$HERE" "$SSID" "$PASS" "$BROKER_IP" "$NO_NET" "$(date +%s)" <<'PY'
import os, sys
C, HERE, ssid, pw, ip, no_net, epoch = sys.argv[1:8]
def edit(p, f):
    t = open(C + '/' + p).read(); t = f(t); open(C + '/' + p, 'w').write(t)
def need(t, s):
    if s not in t: raise SystemExit('patch point missing: ' + s[:60])
    return t
edit('wifi_settings.h', lambda t: need(t, '"Example_SSID"').replace('"Example_SSID"', '"%s"' % ssid).replace('"Example_PASS"', '"%s"' % pw))
def app(t):
    a = '    UART_PRINT("Connected to AP. Starting MQTT...\\r\\n");'
    need(t, a)
    t = t.replace(a, '    UART_PRINT("Connected to AP. Starting MQTT over TLS...\\r\\n");\n    mqtt_tls_run((uint32_t)gIp4Addr);\n    for (;;) osi_Sleep(60);\n' + a)
    t = t.replace('static ip4addr_t gIp4Addr', 'extern void mqtt_tls_run(uint32_t ip4);\nstatic ip4addr_t gIp4Addr', 1)
    w = '    rc = WIFI_IF_start(OnWifiEvent, WIFI_SERVICE_LVL_IP, 10000, &hWifiConn);'
    need(t, w)
    if no_net == '1':
        t = t.replace(w, '    UART_PRINT("[net] no network profile at build time: this image joins no network and sends nothing. Build with NET_PROFILE=<file> (cc35x1/netprofile.sh).\\r\\n");\n    for (;;) osi_Sleep(60);\n' + w, 1)
    f = '        while (1)\n        {\n            WIFI_IF_scan(WLAN_ROLE_STA);'
    need(t, f)
    t = t.replace(f, '        UART_PRINT("[net] join failed; this image joins only its build-time network and does not offer others. Waiting.\\r\\n");\n        for (;;) osi_Sleep(60);\n' + f, 1)
    return t.replace('I2C_transfer(i2c, &i2cTransaction)', '0') if os.environ.get('MQ_SKIP_I2C') else t
edit('mqtt_client_app.c', app)
def mk(t):
    need(t, 'freertos_main_freertos.obj $(patsubst')
    t = t.replace('freertos_main_freertos.obj $(patsubst', 'freertos_main_freertos.obj mqtt_tls_app.obj mqtt_core.obj $(patsubst', 1)
    defs = '-DMQ_BROKER_IP=\\"%s\\" -DMQ_HOST=\\"nbserver.local\\" -DMQ_PORT=8883 -DMQ_BADCA_PORT=8884 -DMQ_BUILD_EPOCH=%s' % (ip, epoch)
    t = t.replace('CFLAGS += -I../.. \\', 'CFLAGS += -I../.. -I%s %s \\' % (HERE, defs), 1)
    rules = ''.join('\n%s.obj: %s\n\t@ echo Building $@\n\t$(V) $(CC) $(CFLAGS) -c $< -o $@\n' % (n, p) for n, p in
                    [('mqtt_tls_app', '../../mqtt_tls_app.c'), ('mqtt_core', HERE + '/mqtt_core.c')])
    i = t.index('button_if.obj:')
    return t[:i] + rules.lstrip('\n') + '\n' + t[i:]
edit('freertos/ticlang/makefile', mk)
PY
make -C "$C/freertos/ticlang" SIMPLELINK_WIFI_SDK_INSTALL_DIR="$SDK" SIMPLELINK_WIFI_TOOLBOX_INSTALL_DIR="$TB" SYSCONFIG_TOOL="$SYSCFG" TICLANG_ARMCOMPILER="$CGT" GCC_ARMCOMPILER= > "$RUN/b.log" 2>&1 \
 && echo "ok: $C/freertos/ticlang/mqtt_client.out" || { echo FAILED; grep -m12 -i "error" "$RUN/b.log"; exit 1; }
grep -A12 "MEMORY CONFIGURATION" "$C/freertos/ticlang/mqtt_client.map" | grep -E "FLASH|RAM"
