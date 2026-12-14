#!/bin/bash
# alive.sh <probe serial> <zephyr.elf> <runs>
# For an image with no console (Zephyr v4.5.0 has no UART for this board): flash it, then <runs> times reset the board and
# read the kernel's 64-bit tick counter (the symbol curr_tick, 10,000 ticks a second) twice with DSLite, 3 s apart.
# PASS when the second value is larger: the kernel booted and its timer interrupt keeps running.
# This proves liveness only; the gap between reads includes DSLite's connect time, so the tick difference is not a clock test.
set -u
S="$1"; E="$2"; N="$3"
REPO="$(cd "$(dirname "$0")/../../.." && pwd)"
DS=/Applications/ti/ccs2101/ccs/ccs_base/DebugServer/bin/DSLite
XR=/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xds110reset
# NM is the SDK nm, for example $HOME/zephyr-sdk-0.17.4/arm-zephyr-eabi/bin/arm-zephyr-eabi-nm
NM="${NM:?set NM}"
ADDR=0x$($NM "$E" | awk '$3=="curr_tick"{print $1}')
T="${TMPDIR:-/tmp}/alive-$S"; mkdir -p "$T"
python3 "$REPO/tools/frl/frl.py" flash --board mspm33c321a --image "$E" --probe "$S" 2>&1 | tail -1
pass=0
for i in $(seq 1 "$N"); do
  "$XR" -s "$S" -a toggle -d 200 >/dev/null 2>&1; sleep 2
  "$DS" memory -c "$REPO/mspm33c321a/MSPM33C321A_$S.ccxml" -r "$ADDR,2" -s 32 -o "$T/a.bin" >/dev/null 2>&1
  sleep 3
  "$DS" memory -c "$REPO/mspm33c321a/MSPM33C321A_$S.ccxml" -r "$ADDR,2" -s 32 -o "$T/b.bin" >/dev/null 2>&1
  a=$(python3 -c "import struct,sys;print(struct.unpack('<Q',open('$T/a.bin','rb').read(8))[0])" 2>/dev/null || echo -1)
  b=$(python3 -c "import struct,sys;print(struct.unpack('<Q',open('$T/b.bin','rb').read(8))[0])" 2>/dev/null || echo -1)
  if [ "$a" -ge 0 ] && [ "$b" -gt "$a" ]; then r=PASS; pass=$((pass+1)); else r=FAIL; fi
  echo "RUN $i: $r  tick $a then $b at $ADDR"
done
echo "RESULT $pass/$N"
[ "$pass" = "$N" ]
