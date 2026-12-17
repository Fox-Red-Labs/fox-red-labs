#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Sign the image build.sh made and program it with TI's Toolbox. NOT RUN in this build: the Toolbox could not connect (error -615).
#   ports/mqtt-tls-cc35x1/flash.sh <probe serial>
# The board cannot be read back, so there is no backup and no restore: the only way back is another signed image (a Network Terminal
# image from the Toolbox's binaries folder, or the radio-off image of a build made without NET_PROFILE). Programming rewrites the primary
# slots, never the fuses. Hold the probe's lock before running this, and do not run it on a network anyone depends on.
set -eu
PROBE="${1:?probe serial}"
HERE="$(cd "$(dirname "$0")" && pwd)"; TOP="$(cd "$HERE/../.." && pwd)"
SDK=/Applications/ti/simplelink_wifi_sdk_10_20_00_39; TB=/Applications/ti/simplelink_wifi_toolbox_macos_4_3_23
B="$TOP/out/cc35x1/mqtt-tls/m/freertos/ticlang"
make -s -f "$TB/scripts/makefile" all SDK_DIR="$SDK" SYSCONFIG_ARTIFACT="$B" BUILD_DIR="$B" BUILD_ARTIFACT="$B/mqtt_client.out" TOOLBOX_DIR="$TB"
"$TB/simplelink-wifi-toolbox" programmer -i XDS110 -param1 "$PROBE" programming --tool_settings "$B/tool_settings.json"
/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xds110reset -s "$PROBE"
