#!/bin/bash
# Read the firmware's start-up counters through the debug probe without halting or writing, after a pulse on the reset line.
# Usage: host/read_ready.sh <probe serial> <map file> [runs]
# gFrlCycles[0]: CPU cycles (80 MHz) from SysTick start to the end of usbd_initialize; [1]: to the USB configured event;
# [2]: to the first CDC OUT byte (0xFFFFFFFF until a host sends). gStats: bytes in, bytes out, HID reports, events.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; P="$1"; MAP="$2"; N="${3:-3}"
A_CYC=$(awk '$2=="gFrlCycles"{print $1; exit}' "$MAP"); A_ST=$(awk '$2=="gStats"{print $1; exit}' "$MAP")
XR=/Applications/ti/uniflash_9.6.0/simplelink/imagecreator/bin/xds110reset
for i in $(seq 1 "$N"); do
  "$XR" -s "$P" > /dev/null 2>&1; sleep 2.5
  out=$("$REPO/ports/usb-dfu-g5187/host/ocd.sh" "$P" "mdw 0x$A_CYC 3" "mdw 0x$A_ST 4" 2>&1 | grep -E "^0x$A_CYC|^0x$A_ST")
  c=($(echo "$out" | grep "^0x$A_CYC" | sed 's/^[^:]*: *//')); st=($(echo "$out" | grep "^0x$A_ST" | sed 's/^[^:]*: *//'))
  python3 - "$i" "${c[0]:-0}" "${c[1]:-0}" "${c[2]:-0}" "$((16#${st[0]:-0}))" "$((16#${st[1]:-0}))" "$((16#${st[2]:-0}))" "$((16#${st[3]:-0}))" <<'PY'
import sys
i=sys.argv[1]; v=[int(x,16) for x in sys.argv[2:5]]
f=lambda c: "n/a" if c==0xFFFFFFFF else "%d cycles (%.3f ms)" % (c, c/80000.0)
st=sys.argv[5:9]
print("run %s: usbd_initialize done %s; configured %s; first CDC byte %s; gStats bytes in %s, out %s, hid reports %s, events %s" % ((i,)+tuple(f(x) for x in v)+tuple(st)))
PY
done
