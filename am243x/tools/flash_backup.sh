#!/bin/bash
# Read the LP-AM243x's whole 64 MB OSPI flash over the debug probe, twice, and check the two reads match.
#   flash_backup.sh <output dir> [XDS110 serial; else FRL_PROBE or FRL_CCXML]
# Read only: it loads nothing and writes nothing to the board. Uses the no-GEL connection file and DSLite's memory
# read of the memory-mapped window (0x60000000, 16 reads of 4 MB). UNTESTED on AM243x: after the first real read, check the upper 32 MB is not a copy
# of the lower (the AM263P window mirrored), and that this connection file needs no GEL variant.
# To compare a later read with a backup:  cmp -l <old>/full_a.bin <new>/full_a.bin | head
set -eu
O="${1:?output dir}"; mkdir -p "$O"
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
S="${2:-${FRL_PROBE:-${AM243X_SERIAL:-$(python3 "$REPO/tools/frl/labprobe.py" am243x)}}}"
if [ -n "${FRL_CCXML:-}" ]; then C="$FRL_CCXML"
elif [ -n "$S" ]; then C="$(mktemp -d)/am243x.ccxml"; sed "s/{SERIAL}/$S/g" "$REPO/tools/frl/ccxml/am243x_xds110.ccxml" > "$C"
else echo "set FRL_PROBE=<probe serial> or FRL_CCXML=<connection file>"; exit 2; fi
D="$(python3 "$REPO/tools/frl/toolpath.py" dslite)" || exit 2
for pass in a b; do rm -f "$O/full_$pass.bin"
  for i in $(seq 0 15); do
    A=$(printf "0x%X" $((0x60000000 + i * 4194304)))
    "$D" memory -c "$C" -r "$A,1048576" -o "$O/c.bin" > "$O/c.log" 2>&1 || { echo "FAIL pass $pass read $i"; tail -3 "$O/c.log"; exit 1; }
    cat "$O/c.bin" >> "$O/full_$pass.bin"
  done
done
rm -f "$O/c.bin"
# a read of the window before the boot ROM or a driver has set up the flash controller returns one value throughout
# (all zeros after a debugger System Reset, and after a power cycle with the boot switches in development boot,
# seen 2026-10-11): refuse to call that a backup
python3 -c "import sys; d=open(sys.argv[1],'rb').read(1<<20); sys.exit(0 if len(set(d)) > 1 else 1)" "$O/full_a.bin" || {
  echo "FAIL: the first 1 MB is one byte value throughout; the flash window is not mapped. In development boot nothing maps it at power-up: our good reads all came right after a program that opened the flash (the XIP flasher), and opening it can rewrite sector 0x80000 (bench/xip/README.md)."; exit 1; }
cmp "$O/full_a.bin" "$O/full_b.bin" && echo "BACKUP OK: two reads match, $(stat -f %z "$O/full_a.bin") bytes" && shasum -a 256 "$O/full_a.bin"
