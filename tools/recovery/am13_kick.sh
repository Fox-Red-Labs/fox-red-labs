#!/bin/bash
# LP-AM13E230 boot-loop kick until the next reset: no flash write, no erase. Use am13_vtor_fix.sh for the lasting fix.
#   am13_kick.sh <probe serial> <log folder>
# Same symptom and cause as am13_vtor_fix.sh. Steps: wait-for-debug hold, VTOR 0, MSP and PC from flash words 0 and 1, run;
# then a plain attach three times (exit 0 when all three examine the core). The loop returns after the next reset.
set -u
P=${1:?probe serial}; O=${2:?log folder}; mkdir -p "$O"
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
OCD=$(python3 "$REPO/tools/frl/toolpath.py" ti_openocd) || exit 2
SCRIPTS=$(dirname "$(dirname "$OCD")")/share/openocd/scripts
WFD="$REPO/ports/tflm-examples/host/wait_for_debug.tcl"; CFG="$REPO/am13e230/tools/openocd-swd.cfg"
for f in "$WFD" "$CFG" "$HERE/am13_dap_only.cfg" "$HERE/am13_dapread.tcl" "$HERE/am13_kick.tcl"; do [ -f "$f" ] || { echo "missing $f"; exit 2; }; done
T() { perl -e 'alarm shift; exec @ARGV' "$@"; }
T 40 "$OCD" -s "$SCRIPTS" -c "adapter serial $P" -f "$HERE/am13_dap_only.cfg" -f "$WFD" -f "$HERE/am13_kick.tcl" -f "$HERE/am13_dapread.tcl" \
  -c "init; poll 3; if {[catch {wfd} r]} {echo \"wfd ERR \$r\"}; if {[catch {kick} r]} {echo \"kick ERR \$r\"}; poll 5; shutdown" > "$O/kick.log" 2>&1
grep -E "halted|flash vec|set:|after run|ERR|t=" "$O/kick.log"
ok=0
for i in 1 2 3; do
  T 25 "$OCD" -s "$SCRIPTS" -c "adapter serial $P" -f "$CFG" \
    -c "init; echo [mdw 0x0 2]; halt 1000; echo \"PC [reg pc]\"; resume; shutdown" > "$O/attach-$i.log" 2>&1
  grep -q "Examination succeed" "$O/attach-$i.log" && ok=$((ok+1)); sleep 1
done
echo "plain attach: $ok of 3"; [ $ok -eq 3 ]
