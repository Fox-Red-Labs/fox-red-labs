#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Host tests of the light box logic (lightbox_logic.c).   portability/holiday-lights/boards/mspm33c321a/host/run.sh
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
HL="$HERE/../../.."
OUT="${TMPDIR:-/tmp}/lightbox-host.$$"; mkdir -p "$OUT"; trap 'rm -rf "$OUT"' EXIT
cc -std=c99 -Wall -Wextra -pedantic -O2 -I"$HERE/.." -I"$HL/link" "$HERE/test_lightbox.c" "$HERE/../lightbox_logic.c" "$HL/link/hl_link.c" -o "$OUT/test_lightbox"
"$OUT/test_lightbox"
