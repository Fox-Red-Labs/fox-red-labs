#!/bin/bash
# restore_dslite.sh <backup folder> <probe serial>: put the backed-up main flash back with DSLite and prove it. Use it to put the board back while this image runs
# (`frl identify` and `frl backup` stop with FRL-E006 then, because OpenOCD cannot attach; DSLite can). Writes main flash only (no reset or run flags, no mass erase) and never writes NONMAIN.
# <backup folder> is the folder `frl backup` printed; it holds main-flash.bin and NONMAIN.bin.
# Then reads main flash (0x0, 0x20000 words) and NONMAIN (0x60100000, 0x800 words) back and compares their sha256 with the backup's.
[ -f "${1:-}/main-flash.bin" ] && [ -n "${2:-}" ] || { echo "usage: restore_dslite.sh <backup folder> <probe serial>   (nothing was sent to a probe)" >&2; exit 2; }
HERE="$(cd "$(dirname "$0")" && pwd)"; BK="$1"
DSLITE="${DSLITE:-/Applications/ti/uniflash_9.6.0/deskdb/content/TICloudAgent/osx/ccs_base/DebugServer/bin/DSLite}"
[ -x "$DSLITE" ] || { echo "DSLite not found at $DSLITE (set DSLITE)" >&2; exit 2; }
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
sed -e "s/@SERIAL@/$2/g" -e "s/@DEV@/AM13E23019/g" "$HERE/board/ccxml.template" > "$T/c.ccxml"
python3 "$HERE/host/bin2hex.py" "$BK/main-flash.bin" "$T/restore.hex"
"$DSLITE" flash -c "$T/c.ccxml" -e -f -v "$T/restore.hex" 2>&1 | grep -E "verification|Failed|rror|Success"
"$DSLITE" memory -c "$T/c.ccxml" -s 32 -r 0x0,0x20000 -o "$T/main.bin" -t 120 > /dev/null 2>&1
"$DSLITE" memory -c "$T/c.ccxml" -s 32 -r 0x60100000,0x800 -o "$T/nonmain.bin" -t 60 > /dev/null 2>&1
a=$(shasum -a 256 "$BK/main-flash.bin" | cut -c1-64); b=$(shasum -a 256 "$T/main.bin" | cut -c1-64)
c=$(shasum -a 256 "$BK/NONMAIN.bin" | cut -c1-64); d=$(shasum -a 256 "$T/nonmain.bin" | cut -c1-64)
echo "main flash: backup $a read-back $b $([ "$a" = "$b" ] && echo MATCH || echo MISMATCH)"
echo "NONMAIN:    backup $c read-back $d $([ "$c" = "$d" ] && echo MATCH || echo MISMATCH)"
