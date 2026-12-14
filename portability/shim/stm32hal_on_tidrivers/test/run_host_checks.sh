#!/bin/bash
# Host tests of the layer's pure checks (a second), and the generated header's freshness. Run before any commit that touches this folder.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
cc -Wall -Wextra -Werror -I"$HERE" "$HERE/test/host_checks.c" -o "$T/hc" && "$T/hc"
bash "$HERE/check_header_fresh.sh"
# check_st.py must count boots (Codex item 20): one message per boot, at most two boots; a repeated message in one boot or a reset loop fails
M="UART Printf Example: retarget the C library printf function to the UART"
mk() { { echo "# 9600 8O1, host time"; for t in "$@"; do printf '[%8s] \n[%8s] \r\n %s\n' "$t" "$t" "$M"; done; } > "$T/st_uart_printf-$N.log"; python3 "$HERE/examples/check_st.py" "$T/st_uart_printf-$N.log" | grep -o "PASS\|FAIL"; }
N=one;   [ "$(mk 8.5)" = PASS ] || { echo "check_st: one boot should PASS"; exit 1; }
N=two;   [ "$(mk 8.5 10.0)" = PASS ] || { echo "check_st: two boots (flash reset) should PASS"; exit 1; }
N=loop;  [ "$(mk 8.5 10.0 11.5 13.0)" = FAIL ] || { echo "check_st: a reset loop must FAIL"; exit 1; }
{ echo "# 9600 8O1"; printf '[   8.5] \n %s\n[   8.6] \n %s\n' "$M" "$M"; } > "$T/st_uart_printf-dup.log"
[ "$(python3 "$HERE/examples/check_st.py" "$T/st_uart_printf-dup.log" | grep -o 'PASS\|FAIL')" = FAIL ] || { echo "check_st: the message twice in one boot must FAIL"; exit 1; }
echo "check_st boot counting ok"
