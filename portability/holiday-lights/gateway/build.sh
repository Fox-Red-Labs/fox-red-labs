#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Lights gateway for the LP-CC1354P10-1: TI's rfPacketRx example (SimpleLink F2 SDK 8.33.00.16) with lights_gateway.c in
# place of rfPacketRx.c, the frequency set to 915 MHz and a serial port added. Build only: this script never flashes.
# Usage: build.sh [work folder]      (default out/cc1354p10/holiday-lights-gateway under the repo, which git ignores)
#   FRL_F2_SDK=<F2 SDK folder>       when the SDK is not in a TI install folder; it needs its built libraries
#                                    (TI's installer has them; for the GitHub copy see cc1354p10/radio-rx/README.md)
#   F2_EXAMPLE=<rfPacketRx folder>   when the example is not inside the SDK (the GitHub SDK keeps examples in another repo)
#   GW_TX_DBM=<level>                transmit level from the radio's table (default 10)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; TOP="$(cd "$HERE/../../.." && pwd)"
TP="$TOP/tools/frl/toolpath.py"
F2SDK="$(python3 "$TP" f2_sdk --path)" || exit 2
SYSCFG="$(python3 "$TP" sysconfig --version 1.28.0)" || exit 2
CC="$(python3 "$TP" ticlang --path)" || exit 2
EX="${F2_EXAMPLE:-$F2SDK/examples/nortos/LP_EM_CC1354P10_1/prop_rf/rfPacketRx}"
[ -f "$EX/rfPacketRx.syscfg" ] || { echo "TI's rfPacketRx example not found in $EX: set F2_EXAMPLE=<its folder>" >&2; exit 2; }
W="${1:-$TOP/out/cc1354p10/holiday-lights-gateway}"
rm -rf "$W"; mkdir -p "$W"; cp -R "$EX" "$W/rx"
if [ -n "${GW_TX_DBM:-}" ]; then
  case "$GW_TX_DBM" in -[0-9]*|[0-9]*) ;; *) echo "GW_TX_DBM: a whole number of dBm" >&2; exit 2 ;; esac
  { echo "#define GW_TX_DBM ($GW_TX_DBM)"; cat "$HERE/lights_gateway.c"; } > "$W/rx/rfPacketRx.c"
else
  cp "$HERE/lights_gateway.c" "$W/rx/rfPacketRx.c"
fi
cat >> "$W/rx/rfPacketRx.syscfg" <<'SYS'

/* ======== holiday lights gateway (added by gateway/build.sh) ======== */
/* 915 MHz: the box's radio pack is the 902 to 928 MHz variant. The rest is TI's default 50 kbps 2-GFSK PHY. */
phyInst.carrierFrequency = 915;
/* the serial port on the XDS110 backchannel */
const UART2  = scripting.addModule("/ti/drivers/UART2", {}, false);
const UART21 = UART2.addInstance();
UART21.$name = "CONFIG_UART2_0";
if (system.deviceData.board && system.deviceData.board.components.XDS110UART) {
    UART21.$hardware = system.deviceData.board.components.XDS110UART;
}
SYS
cd "$W/rx/ticlang"
make SIMPLELINK_CC13XX_CC26XX_SDK_INSTALL_DIR="$F2SDK" SYSCONFIG_TOOL="$SYSCFG" TICLANG_ARMCOMPILER="$CC" GCC_ARMCOMPILER= IAR_ARMCOMPILER= > "$W/build.log" 2>&1 \
  || { grep -E "rror|undefined" "$W/build.log" | sort -u | head -20 >&2; echo "build failed: see $W/build.log" >&2; exit 1; }
cp rfPacketRx.out "$W/lights_gateway.out"
# main flash only, from address 0: the board keeps its own CCFG (the boot configuration at 0x50000000)
"$CC/bin/tiarmobjcopy" -O binary --remove-section=.ccfg rfPacketRx.out "$W/lights_gateway_main.bin"
echo "built $W/lights_gateway.out and lights_gateway_main.bin ($(wc -c < "$W/lights_gateway_main.bin" | tr -d " ") bytes of main flash)"
"$CC/bin/tiarmsize" "$W/lights_gateway.out"
