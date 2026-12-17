#!/bin/bash
# Put the board back from a backup made by backup.sh, then read it back and compare.
#   DSLITE=<path to UniFlash's dslite.sh> CCXML=<absolute path to the board's .ccxml> ports/zephyr-cc27xx/restore.sh <backup folder>
# The load erases main flash, CCFG and SCFG and writes them from the backup. Expect main flash to differ from the backup
# only in bytes that changed after the load (suspected: the restored program wrote them; the writer was not identified); the script prints how many bytes differ.
set -eu
: "${DSLITE:?set DSLITE to UniFlash's dslite.sh}"; : "${CCXML:?set CCXML to the absolute path of the board's .ccxml}"
B="${1:?usage: restore.sh <backup folder>}"; H="$(cd "$(dirname "$0")" && pwd)/host"
python3 "$H/restore_tool.py" hex "$B" "$B/restore.hex"
"$DSLITE" --mode flash -c "$CCXML" -e -f -u "$B/restore.hex" > "$B/restore-flash.log" 2>&1 || { tail -3 "$B/restore-flash.log"; echo "FAILED: load; the board may be without CCFG and SCFG, repeat the restore" >&2; exit 1; }
sleep 2
"$DSLITE" --mode memory -c "$CCXML" -r 0x0,0x3A000 -o "$B/after-flash.bin" > /dev/null
"$DSLITE" --mode memory -c "$CCXML" -r 0x4E020000,0x200 -o "$B/after-CCFG.bin" > /dev/null
"$DSLITE" --mode memory -c "$CCXML" -r 0x4E040000,0x100 -o "$B/after-SCFG.bin" > /dev/null
python3 "$H/restore_tool.py" compare "$B"
