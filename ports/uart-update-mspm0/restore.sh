#!/bin/bash
# restore.sh <backup folder> <probe serial>: put the backed-up main flash back and prove it. <backup folder> holds main-flash.bin, a copy of main flash (131,072 bytes) read before you started.
# Writes main flash only (DSLite, the usual main-memory erase and a 128 kB image load; no NONMAIN, no data flash, no mass-erase operation), then reads main flash back with
# OpenOCD (attach without reset) into a temporary folder and compares it with the backup. The backup folder is only read, never written to.
[ -f "${1:-}/main-flash.bin" ] && [ -n "${2:-}" ] || { echo "usage: restore.sh <backup folder> <probe serial>   (nothing was sent to a probe)" >&2; exit 2; }
[ "$(wc -c < "$1/main-flash.bin" | tr -d ' ')" = 131072 ] || { echo "main-flash.bin is not 131072 bytes" >&2; exit 2; }
HERE="$(cd "$(dirname "$0")" && pwd)"; BK="$1"
DSLITE="${DSLITE:-/Applications/ti/uniflash_9.6.0/deskdb/content/TICloudAgent/osx/ccs_base/DebugServer/bin/DSLite}"
OCD="${OCD:-$HOME/xpack-openocd-0.12.0-7}"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
sed -e "s/@SERIAL@/$2/g" "$HERE/board/ccxml.template" > "$T/c.ccxml"; cp "$BK/main-flash.bin" "$T/restore.bin"
"$DSLITE" flash -c "$T/c.ccxml" -e -f -v "$T/restore.bin,0x0" 2>&1 | grep -E "verification|Failed|rror|Success"
"$OCD/bin/openocd" -s "$OCD/openocd/scripts" -c "adapter driver xds110" -c "adapter serial $2" -c "adapter speed 2500" -c "set DAP_SWD_ID 0x6ba02477" -f target/ti_mspm0.cfg \
  -c "mspm0x.cpu configure -event examine-start {}" -c "gdb_port disabled" -c "tcl_port disabled" -c "telnet_port disabled" -c "catch {init}" -c "mspm0x.cpu arp_examine" \
  -c "halt" -c "dump_image $T/readback.bin 0x0 0x20000" -c "shutdown" > "$T/ocd.log" 2>&1
a=$(shasum -a 256 "$BK/main-flash.bin" | cut -c1-64); b=$(shasum -a 256 "$T/readback.bin" | cut -c1-64)
echo "main flash: backup $a read-back $b $([ "$a" = "$b" ] && echo MATCH || echo MISMATCH) ($(wc -c < "$T/readback.bin" | tr -d ' ') bytes read back)"
