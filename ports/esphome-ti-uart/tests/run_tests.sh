#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Host tests for the TI UART backend. UBSan only: an empty program built with AddressSanitizer did not exit within 20 s on the build Mac (logs/asan-empty-program.txt), so no AddressSanitizer run was made.
# Needs: python3 (with ESPHome importable for the source-patch tests; set ESPHOME_PY to the venv's python) and the Mac's clang++. `run_tests.sh all` runs three times and keeps logs/test-run1..3.txt.
set -u
cd "$(dirname "$0")"
PY="${ESPHOME_PY:-python3}"
SITE="$("$PY" -c 'import esphome, os; print(os.path.dirname(os.path.dirname(esphome.__file__)))' 2>/dev/null || true)"
mkdir -p ../build ../logs
run_once() {
  echo "## python: config and source-patch tests"
  PYTHONDONTWRITEBYTECODE=1 "$PY" -m unittest -v test_uart_ti 2>&1 | tail -n 40 || return 1
  if [ -z "$SITE" ]; then echo "SKIP C++ host test: ESPHome not importable (set ESPHOME_PY)"; return 1; fi
  echo "## C++: TiUartComponent against a fake UART2 and ESPHome's real uart_component.h"
  clang++ -std=c++20 -O1 -g -Wall -Wextra -Wno-unused-parameter -fsanitize=undefined -fno-sanitize-recover=undefined \
    -Istubs -I../components/cc27xx/shim -I"$SITE" test_uart_f3_host.cpp "$SITE/esphome/components/uart/uart_component.cpp" -o ../build/test_uart_f3_host || return 1
  perl -e "alarm 60; exec @ARGV" ../build/test_uart_f3_host
}
if [ "${1:-}" = all ]; then
  for n in 1 2 3; do run_once > ../logs/test-run$n.txt 2>&1 && echo "run $n ok: $(tail -1 ../logs/test-run$n.txt)" || echo "run $n FAILED"; done
else
  run_once
fi
