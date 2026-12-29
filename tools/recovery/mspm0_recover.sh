#!/bin/bash
# MSPM0 recovery ladder, non-erasing: mspm0_recover.sh <board id> <probe serial> [backup folder]
#   1 read the debug port, 2 release nRST, 3 list the access ports, 4 wait-for-debug hold, 5 halt at the first instruction,
#   6 to 8 report vector table, PC and reset cause. One line per step. Only when a backup folder is given (it holds main-flash.bin,
#   as `frl backup` writes it) does it then program MAIN flash and read it back to compare
#   (the read-back file and a one-line result stay in the backup folder); it never writes NONMAIN, never mass-erases
#   and never runs a factory reset or BSL command. Takes the probe by serial only; the caller holds the probe lock.
# Boards (PWR-AP = index of the power access port, IDR 0x002E0002, seen on the board itself; "tried" = what has run on a real board):
#   mspm0c1104  AP4  tried 2026-10-19 (reset loop, recovered)       mspm0g5187  AP4  tried 2026-11 and 2026-12-08 (recovered)
#   mspm0l2228  AP4  tried 2026-12-07 (debug port closed after an interrupted session; recovered)
#   A debug port that answers OpenOCD with xds110 error -615 (after `frl identify` on a looping chip, or a fallback scan) needs
#   one TI DSLite connect first: tools/recovery/mspm0_reconnect.sh does that, then runs this ladder (tried on the G5187, 2026-12-08).
#   mspm0g3519  AP4  tried 2026-12-20 (debug port silent after a restore and a hub-port cycle; recovered, ladder ran to step 8)
#   mspm0l1306 mspm0g3507 mspm0l1105 ...: not tried (same debug subsystem; check the AP index with step 3 first)
set -u
BOARD=${1:?board id}; SERIAL=${2:?probe serial}; BACKUP=${3:-}
case $BOARD in
  mspm0c1104|mspm0g5187|mspm0l2228|mspm0g3519) PWRAP=4 ;;
  *) echo "STEP 0: $BOARD not tried: only mspm0c1104, mspm0g5187, mspm0l2228 and mspm0g3519 have a table entry; add one after step 3 shows its power port"; exit 2 ;;
esac
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
OCD=${FRL_OPENOCD:-$(python3 "$REPO/tools/frl/toolpath.py" openocd 2>/dev/null)}; [ -n "$OCD" ] || OCD=$(command -v openocd)
SCRIPTS=${FRL_OPENOCD_SCRIPTS:-$(dirname "$(dirname "$OCD")")/openocd/scripts}
base=(-s "$SCRIPTS" -c "adapter driver xds110" -c "adapter serial $SERIAL" -c "transport select swd" -c "adapter speed 100" -c "reset_config srst_only srst_nogate"
      -c "swd newdap chip cpu -expected-id 0" -c "dap create chip.dap -chain-position chip.cpu" -c "gdb_port disabled" -c "tcl_port disabled" -c "telnet_port disabled")
PROBE=$SERIAL "$OCD" "${base[@]}" -c "set DAP chip.dap" -c "set PWRAP $PWRAP" -c "set SERIAL $SERIAL" -f "$HERE/mspm0_recover.tcl" 2>&1 | grep -E "^STEP|SWD DPIDR|Error" | sed 's/^Info : //'
if [ -z "$BACKUP" ]; then echo "STEP 9: no backup folder given: nothing written"; exit 0; fi
IMG="$BACKUP/main-flash.bin"; [ -f "$IMG" ] || { echo "STEP 9: $IMG not found"; exit 3; }
OUT=$(mktemp -d); trap 'rm -rf "$OUT"' EXIT; cp "$IMG" "$OUT/img.bin"; SRC="$IMG"; IMG="$OUT/img.bin"   # a copy with a path OpenOCD can take (no spaces)
# second session: the target file without its examine-start hook (it pulses a system reset), hold and halt again, program main flash, compare
PROBE=$SERIAL "$OCD" -s "$SCRIPTS" -c "adapter driver xds110" -c "adapter serial $SERIAL" -c "adapter speed 100" -c "reset_config srst_only srst_nogate" \
  -c "set DAP_SWD_ID 0x6ba02477" -f target/ti_mspm0.cfg -c "mspm0x.cpu configure -event examine-start {}" -c "gdb_port disabled" -c "tcl_port disabled" -c "telnet_port disabled" \
  -c "catch {init}" -c "mspm0x.cpu arp_examine" -c halt -c "flash write_image erase $IMG 0x0 bin" -c "verify_image $IMG 0x0 bin" -c "dump_image $OUT/back.bin 0x0 [file size $IMG]" \
  -c "mww 0xE000EDFC 0" -c "mww 0xE000EDF0 0xA05F0000" -c "mspm0_board_reset" -c shutdown > "$OUT/prog.log" 2>&1
grep -E "verified|Error|wrote" "$OUT/prog.log" | sed -e 's/^/STEP 9: /' -e 's# from file [^ ]*# #' | head -6
KEPT=none
if [ -f "$OUT/back.bin" ]; then KEPT="recover-readback-$(date +%Y%m%d-%H%M%S).bin"; cp "$OUT/back.bin" "$BACKUP/$KEPT" || KEPT="not saved"; fi
note() { echo "$(date +%Y-%m-%dT%H:%M:%S) $BOARD main flash $1; image sha256 $(shasum -a 256 < "$IMG" | cut -c1-16); read-back file $KEPT" >> "$BACKUP/recover-result.txt"; }
if [ -f "$OUT/back.bin" ] && [ "$(shasum -a 256 < "$OUT/back.bin" | cut -c1-16)" = "$(shasum -a 256 < "$IMG" | cut -c1-16)" ]; then echo "STEP 10: main flash read back equals $SRC (sha256 $(shasum -a 256 < "$IMG" | cut -c1-16)); board reset and running"; note "read back equal"; else note "read-back NOT shown equal"; echo "STEP 10: read-back compare NOT shown equal; last lines of the programming session:"; tail -12 "$OUT/prog.log" | sed "s/^/    /"; exit 4; fi
