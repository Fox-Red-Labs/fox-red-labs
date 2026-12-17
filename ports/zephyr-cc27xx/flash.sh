#!/bin/bash
# Load a .hex made by host/make_hex.py onto the LP-EM-CC2755P10 with DSLite, up to 4 tries.
# The load erases main flash, CCFG and SCFG first and writes all three from the hex (the hex carries the board's own CCFG and SCFG).
# DSLite's first write can fail; the script then tries again. No other erase option is used.
#   DSLITE=<path to UniFlash's dslite.sh> CCXML=<absolute path to the board's .ccxml> ports/zephyr-cc27xx/flash.sh <hex> <log prefix>
# The .ccxml is the DSLite target file for the LP-EM-CC2755P10 on your probe.
set -u
: "${DSLITE:?set DSLITE to UniFlash's dslite.sh}"; : "${CCXML:?set CCXML to the absolute path of the board's .ccxml}"
: "${1:?usage: flash.sh <hex> <log prefix>}"; : "${2:?usage: flash.sh <hex> <log prefix>}"
for t in 1 2 3 4; do
  if "$DSLITE" --mode flash -c "$CCXML" -e -f -u "$1" > "$2-try$t.log" 2>&1; then echo "flashed on try $t"; exit 0; fi
  tail -2 "$2-try$t.log"; sleep 3
done
exit 1
