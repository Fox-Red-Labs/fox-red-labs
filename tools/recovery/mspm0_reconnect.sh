#!/bin/bash
# MSPM0 reconnect, then the non-erasing recovery ladder: mspm0_reconnect.sh <board id> <probe serial> [backup folder]
# For a board that stopped answering after a stopped flash write or any bad image (a reset loop), when OpenOCD fails with
# "xds110 command 0x0f returned error -615" or frl says FRL-E008 / FRL-E010 ("no answer on SWD or JTAG").
#   1  one TI DSLite connect that reads 16 bytes of flash. Its core connect fails ("Connection to MSPM0 core failed"): that is
#      expected and not a problem. The connect is what wakes the debug port, so OpenOCD can attach again (3 of 3 on the LP-MSPM0G5187,
#      2026-12-08, after `frl identify` had left the port refusing OpenOCD with -615).
#   2  tools/recovery/mspm0_recover.sh with the same arguments: hold, halt at the first instruction, report. With no backup folder
#      nothing is written; with one, it then writes MAIN flash from <backup>/main-flash.bin and reads it back to compare.
# Never stop this script, or any script that writes flash, while it runs: a write stopped part-way is how the loop starts.
# Do not run `frl identify` on the looping chip in between: before FRL-E008 existed its fallbacks put the port back to -615.
# Takes the probe by serial only; the caller holds the probe lock. Logs: $FRL_RECOVERY_LOGS (default: a temp folder, printed).
set -u
BOARD=${1:?board id (mspm0g5187 ...)}; SERIAL=${2:?probe serial}; BACKUP=${3:-}
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
TPL="$REPO/tools/frl/ccxml/${BOARD}_xds110.ccxml"
[ -f "$TPL" ] || { echo "STEP 0: no connection template for $BOARD ($TPL)"; exit 2; }
DSLITE=$(python3 "$REPO/tools/frl/toolpath.py" dslite) || exit 2
OUT=${FRL_RECOVERY_LOGS:-$(mktemp -d)}; mkdir -p "$OUT"
sed "s/{SERIAL}/$SERIAL/g" "$TPL" > "$OUT/connect.ccxml"
echo "STEP A: DSLite connect (a core error is expected); log $OUT/dslite.log"
"$DSLITE" memory -c "$OUT/connect.ccxml" -r 0x0,16 -o "$OUT/first16.bin" -t 60 > "$OUT/dslite.log" 2>&1
grep -E "Connection to MSPM0 core failed|Error|Failed" "$OUT/dslite.log" | head -2 | cut -c1-160
[ -s "$OUT/first16.bin" ] && echo "STEP A: DSLite read flash: the core answered, nothing more to wake"
# A2: the plain connect did not reach the debug port at all ("DAP Connection Error"; OpenOCD -615 even after it). Hold nRST through
# the probe, connect once while held, release. Proven on the LP-MSPM0G3519, 2026-12-20: the port answered while held and after.
if grep -q "DAP Connection Error" "$OUT/dslite.log"; then
  XR="$(dirname "$(dirname "$DSLITE")")/../common/uscif/xds110/xds110reset"; [ -x "$XR" ] || XR=$(find "$(dirname "$DSLITE")/../.." -name xds110reset -type f 2>/dev/null | head -1)
  if [ -x "$XR" ]; then
    echo "STEP A2: debug port silent: nRST held through the probe for one DSLite connect; log $OUT/dslite-held.log"
    "$XR" -s "$SERIAL" -a assert >/dev/null 2>&1; sleep 2
    "$DSLITE" memory -c "$OUT/connect.ccxml" -r 0x0,16 -o "$OUT/first16-held.bin" -t 60 > "$OUT/dslite-held.log" 2>&1
    "$XR" -s "$SERIAL" -a deassert >/dev/null 2>&1; sleep 1
    grep -E "Connection to MSPM0 core failed|Error|Failed" "$OUT/dslite-held.log" | head -1 | cut -c1-160
  else echo "STEP A2: xds110reset not found beside DSLite; hold nRST by hand for one DSLite connect"; fi
fi
echo "STEP B: the ladder"
exec bash "$HERE/mspm0_recover.sh" "$BOARD" "$SERIAL" ${BACKUP:+"$BACKUP"}
