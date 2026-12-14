#!/bin/bash
# LP-AM13E230 boot loop from a stale GSC VTOR_NS: a remote fix with no flash write, no erase and no mailbox command.
#   am13_vtor_fix.sh <probe serial> <log folder>
# Needs: TI's OpenOCD (found as frl finds it: FRL_TI_OPENOCD, FRL_TI_ROOT or ~/ti), the board on the probe, the caller holding the probe lock.
# Symptom: frl identify answers, but every attach fails (OpenOCD "Examination failed", FRL-E006); AP0 does not answer;
#   PWRAP DPREC0 toggles 0x00600003 / 0x00620003; CFG-AP BOOTDIAG 0x07.
# Cause (2026-12-08): GSC VTOR_NS (0x40047B84) held 0x20000000 (SRAM, all zero), so every reset fetched SP 0 and PC 0, the core
#   locked up (RSTCAUSE 0x15) and reset again. The value survives SYSRST, BOOTRST and a software POR; a USB unplug clears it.
# Steps: 1 wait-for-debug hold (debug-port writes only), 2 write 0 to GSC VTOR_NS, 3 debug SYSRST, 4 plain attach three times.
# Prints one line per step; exits 0 when all three attaches examine the core. Logs: <log folder>/fix.log and attach-1..3.log.
# The probe serial appears in the logs: redact it before a log leaves the notebook (tools/privacy/lab-probe-serials.json).
set -u
P=${1:?probe serial}; O=${2:?log folder}; mkdir -p "$O"
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
OCD=$(python3 "$REPO/tools/frl/toolpath.py" ti_openocd) || exit 2
SCRIPTS=$(dirname "$(dirname "$OCD")")/share/openocd/scripts
WFD="$REPO/ports/tflm-examples/host/wait_for_debug.tcl"; CFG="$REPO/am13e230/tools/openocd-swd.cfg"
for f in "$WFD" "$CFG" "$HERE/am13_dap_only.cfg" "$HERE/am13_dapread.tcl"; do [ -f "$f" ] || { echo "missing $f"; exit 2; }; done
T() { perl -e 'alarm shift; exec @ARGV' "$@"; }
T 40 "$OCD" -s "$SCRIPTS" -c "adapter serial $P" -f "$HERE/am13_dap_only.cfg" -f "$WFD" -f "$HERE/am13_dapread.tcl" \
  -c "init; poll 3; if {[catch {wfd} r]} {echo \"wfd ERR \$r\"}; echo [format \"GSC_VTOR_NS was %08x\" [mrd 0x40047B84]]; mwr 0x40047B84 0x0; mwr 0xE000EDFC 0x0; mwr 0xE000EDF0 0xA05F0000; catch {dbg_sysrst} r; sleep 1000; poll 5; shutdown" > "$O/fix.log" 2>&1
grep -E "halted|GSC|ERR|t=" "$O/fix.log"
ok=0
for i in 1 2 3; do
  T 25 "$OCD" -s "$SCRIPTS" -c "adapter serial $P" -f "$CFG" \
    -c "init; echo \"RSTCAUSE [mdw 0x400B0220]\"; halt 1000; echo \"PC [reg pc]\"; resume; shutdown" > "$O/attach-$i.log" 2>&1
  grep -q "Examination succeed" "$O/attach-$i.log" && ok=$((ok+1)); sleep 1
done
echo "plain attach: $ok of 3"; [ $ok -eq 3 ]
