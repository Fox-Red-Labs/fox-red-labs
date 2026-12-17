#!/bin/bash
# Build the four images for one board: common (Zephyr's flash driver conformance test), nvs, settings, boundary (this folder's app).
#   build-board.sh <tree> <board> <tag> [overlay]
# OUT root defaults to the scratch folder; set WS TC VENV as build.sh says.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; TREE="$1"; BOARD="$2"; TAG="$3"; OVL="${4:-$HERE/overlays/nocode.overlay}"
R="${OUTROOT:?set OUTROOT}/$TAG"; mkdir -p "$R"
O="-DEXTRA_DTC_OVERLAY_FILE=$OVL"
"$HERE/build.sh" "$TREE" "$BOARD" tests/drivers/flash/common "$R/common" "$O" > "$R/common.txt" 2>&1
"$HERE/build.sh" "$TREE" "$BOARD" samples/subsys/kvss/nvs "$R/nvs" "$O" > "$R/nvs.txt" 2>&1
"$HERE/build.sh" "$TREE" "$BOARD" samples/subsys/settings "$R/settings" "$O" "-DEXTRA_CONF_FILE=$HERE/overlays/storage-nvs.conf" > "$R/settings.txt" 2>&1
"$HERE/build.sh" "$TREE" "$BOARD" "../ports-app" "$R/boundary" "$O" > "$R/boundary.txt" 2>&1
grep -H -A3 "Memory region" "$R"/*.txt
