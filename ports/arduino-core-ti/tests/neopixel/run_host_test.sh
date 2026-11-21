#!/bin/bash
set -e
H="$(cd "$(dirname "$0")" && pwd)"; R="$H/../../../.."
cc -I"$H/../../mspm0/cores/ti" -I"$R/portability/holiday-lights" -o "${TMPDIR:-/tmp}/neo_enc_test" "$H/encode_test.c" "$R/portability/holiday-lights/hl_ws2812.c" && "${TMPDIR:-/tmp}/neo_enc_test"
