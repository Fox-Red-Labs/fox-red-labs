#!/bin/bash
# afiskon/stm32-ssd1306 on the LP-MSPM0G3507 through the STM32 HAL shim. Library source is third-party/stm32-ssd1306, unchanged.
set -e
H="$(cd "$(dirname "$0")" && pwd)"; R="$(cd "$H/../../.." && pwd)"
S="$R/portability/shim/stm32hal_on_mspm0"; L="$R/third-party/stm32-ssd1306/ssd1306"
OUT="${OUT:-$H/out}" "$S/build.sh" ssd1306 "$S/test/selftest.syscfg" "$H/main.c" "$L/ssd1306.c" "$L/ssd1306_fonts.c" "$L/ssd1306_tests.c" "-I$H" "-I$L"
