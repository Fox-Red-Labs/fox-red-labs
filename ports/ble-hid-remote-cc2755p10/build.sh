#!/bin/bash
# Recreate and build the Bluetooth LE media remote (HID over GATT) for the LP-EM-CC2755P10 from TI's basic_ble example.
# The app files and the patch are the ones of ports/ble-hid-remote (LP-EM-CC2340R5); the patch's makefile hunk does not
# apply to the CC2755P10 example, so the two make rules are added here. Build only.
set -euo pipefail
SDK=${SDK:-/Applications/ti/simplelink_lowpower_f3_sdk_9_21_00_36_LTS}
SYSCFG=${SYSCFG:-/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh}
CLANG=${CLANG:-/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS}
HERE="$(cd "$(dirname "$0")" && pwd)"; OUT=${OUT:-$HERE/out}
rm -rf "$OUT"; mkdir -p "$OUT"
rsync -a --no-perms --chmod=u+rwX "$SDK/examples/rtos/LP_EM_CC2755P10/ble/basic_ble/" "$OUT/b/"
cp "$HERE/app/hid_remote.c" "$HERE/app/hid_remote.h" "$OUT/b/app/"
( cd "$OUT/b" && patch -p1 -s < "$HERE/basic_ble.patch" || true; rm -f freertos/ticlang/makefile.rej freertos/ticlang/makefile.orig )
python3 - "$OUT/b/freertos/ticlang/makefile" <<'PY'
import sys
p=sys.argv[1]; m=open(p).read()
a="app_app_l2cap_coc.obj: ../../app/app_l2cap_coc.c $(SYSCFG_H_FILES)\n"
assert a in m
add=("app_hid_remote.obj: ../../app/hid_remote.c $(SYSCFG_H_FILES)\n\t@ echo Building $@\n\t$(V) $(CC) $(CFLAGS) -c $< -o $@\n\n"
"common_Services_battery_battery_server.obj: $(SIMPLELINK_LOWPOWER_F3_SDK_INSTALL_DIR)/source/ti/ble/services/battery/src/battery_server.c $(SYSCFG_H_FILES)\n\t@ echo Building $@\n\t$(V) $(CC) $(CFLAGS) -c $< -o $@\n\n")
open(p,"w").write(m.replace(a,add+a,1))
PY
cd "$OUT/b/freertos/ticlang"
make -j4 SIMPLELINK_LOWPOWER_F3_SDK_INSTALL_DIR="$SDK" SYSCONFIG_TOOL="$SYSCFG" TICLANG_ARMCOMPILER="$CLANG"
grep -A8 "MEMORY CONFIGURATION" basic_ble.map | grep -E "FLASH|SRAM"
echo "built: $PWD/basic_ble.hex"
