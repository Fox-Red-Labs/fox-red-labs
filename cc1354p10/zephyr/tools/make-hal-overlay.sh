#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# Make the local cc13x4 HAL overlay for the Zephyr build: a copy of the CC13x4/CC26x4 device
# files (driverlib, register headers, CMSIS header, RF patches, TI's ccfg.c) from the
# SimpleLink CC13xx/CC26xx SDK tree named by SUBG_SIMPLELINK_SDK (default: the copy inside
# a TI Matter checkout at ~/matter-ti). Downloads nothing and needs no root.
#
#   make-hal-overlay.sh            create ~/zephyr-ti/hal-cc13x4 (refuses if it exists)
#
# The copy is used together with the TI drivers and Zephyr DPL in ~/hal_ti/simplelink_lpf2
# (see ../hal/CMakeLists.txt). Prebuilt libraries (driverlib/bin) are left out: the build
# compiles driverlib from source.
set -euo pipefail
SDK=${SUBG_SIMPLELINK_SDK:-$HOME/matter-ti/third_party/ti_simplelink_sdk/repo_cc13xx_cc26xx}
SRC=$SDK/source/ti/devices/cc13x4_cc26x4
D=${CC13X4_HAL:-${SUBG_ZEPHYR_TI:-$HOME/zephyr-ti}/hal-cc13x4}
[ -d "$SRC" ] || { echo "no $SRC" >&2; exit 1; }
[ -e "$D" ] && { echo "$D exists already (remove it to rebuild the overlay)" >&2; exit 1; }
T=$D/source/ti/devices/cc13x4_cc26x4
mkdir -p "$T"
for d in driverlib inc cmsis rf_patches startup_files rom; do
  cp -r "$SRC/$d" "$T/"
done
rm -rf "$T/driverlib/bin"
# The SDK's licence text is at the top of the SDK tree; a partial checkout (tools/fetch-inputs.sh)
# does not have it, and the note below then says so.
LIC=$(ls "$SDK"/license_simplelink_cc13xx_cc26xx_sdk_*.txt 2>/dev/null | head -1 || true)
if [ -n "$LIC" ]; then
  cp "$LIC" "$D/"
  LICNOTE="see each file's header and the SDK licence text beside this file"
else
  LICNOTE="see each file's header; the SDK licence text was not at the top of the SDK tree and is not copied here"
fi
cat > "$D/SOURCE" <<EOT
CC13x4/CC26x4 device files copied from the SimpleLink CC13xx/CC26xx SDK
sdk:  $(basename "${LIC:-unknown}" .txt | sed 's/^license_//')
git:  $(git -C "$SDK" rev-parse HEAD 2>/dev/null || echo unknown)
copied: $(date -u +%Y-%m-%dT%H:%MZ), directories driverlib (without bin/), inc, cmsis, rf_patches, startup_files, rom
licence: $LICNOTE. Do not edit in place.
EOT
cat "$D/SOURCE"
echo "made $D ($(find "$D" -type f | wc -l) files)"
