#!/bin/bash
# Read-only: attach to an LP-AM13E230 that DSLite cannot reach (Error -615), halt it, and read main flash twice.
#   attach_slow.sh <probe serial> <output folder>
# Writes main-a.bin and main-b.bin (512 kB each) and says whether they match. Nothing is written to the chip.
# Needs TI's OpenOCD (FRL_TI_OPENOCD, or ~/ti/ti-openocd).
set -e
P=$1; O=$2; HERE="$(cd "$(dirname "$0")" && pwd)"; OO="${FRL_TI_OPENOCD:-$HOME/ti/ti-openocd}"; mkdir -p "$O"
"$OO/bin/openocd" -s "$OO/share/openocd/scripts" -c "adapter serial $P" -f "$HERE/openocd-swd.cfg" \
  -c "init; halt 2000; echo \"PC [reg pc]\"; echo [mdw 0x0 4]; dump_image $O/main-a.bin 0x0 0x80000; dump_image $O/main-b.bin 0x0 0x80000; shutdown" > "$O/attach.log" 2>&1
grep -E "DPIDR|PC |0x00000000:" "$O/attach.log"
cmp "$O/main-a.bin" "$O/main-b.bin" && echo "two reads identical: $(shasum -a 256 "$O/main-a.bin" | cut -c1-16)"
