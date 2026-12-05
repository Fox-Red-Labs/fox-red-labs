#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Host tests of the lights link (hl_link.c).   portability/holiday-lights/link/host/run.sh [--vectors]
# --vectors prints packed packets for hub/test_hub.py instead of running the checks.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${TMPDIR:-/tmp}/hl-link-host.$$"; mkdir -p "$OUT"; trap 'rm -rf "$OUT"' EXIT
cc -std=c99 -Wall -Wextra -pedantic -O2 "$HERE/test_link.c" "$HERE/../hl_link.c" -o "$OUT/test_link"
"$OUT/test_link" "$@"
