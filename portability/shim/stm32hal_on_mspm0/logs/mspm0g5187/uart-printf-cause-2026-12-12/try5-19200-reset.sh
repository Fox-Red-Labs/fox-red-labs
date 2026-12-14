#!/bin/bash
# three plain resets (no flash, nothing written) with a 19200 8O1 capture open the whole time
cd "$(dirname "$0")/../../.."; D=logs/mspm0g5187/uart-printf-cause-2026-12-12; OC="$HOME"/xpack-openocd-0.12.0-7
for n in 1 2 3; do
  log=$D/try5-19200-reset$n.log; rm -f "$log" "$log.raw"
  python3 capture.py /dev/cu.usbmodemMG0200011 19200 "$log" O "$log.raw" & CAP=$!
  sleep 2; echo "# reset sent" >> "$log"
  python3 ../../../tools/frl/lock.py exec --serial MG020001 -- $OC/bin/openocd -s $OC/openocd/scripts -c "gdb port disabled" -c "tcl port disabled" -c "telnet port disabled" -f interface/xds110.cfg -c "adapter serial MG020001" -c "adapter speed 2500" -f target/ti_mspm0.cfg -c "mspm0x.cpu configure -event examine-start {}" -c init -c "reset run" -c shutdown > "$log.openocd" 2>&1
  echo "# reset tool returned" >> "$log"; sleep 6; kill $CAP 2>/dev/null; wait $CAP 2>/dev/null
  sed -i '' -E 's#/Users/[^/ ]+/#~/#g' "$log.openocd"
  echo "reset $n: $(grep -c 'retarget the C library printf' "$log") message line(s), $(wc -c < "$log.raw" | tr -d ' ') raw bytes"
done
