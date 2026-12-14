#!/bin/bash
# try.sh <name> <image dir name> <seconds>: flash one C1104 image through run.sh under the probe lock, capture the console, then sample PA22 for 3 s through the debug port (no halt, no reset).
cd "$(dirname "$0")/../../.."
D=logs/mspm0c1104/silent-cause-2026-12-12; N="$1"; IMG="$2"; SEC="$3"
export BOARD=mspm0c1104 PROBE=MC110001 CONSOLE=/dev/cu.usbmodemMC1100011 BAUD=115200 PARITY=N
python3 ../../../tools/frl/lock.py exec --serial MC110001 -- ./run.sh out/$IMG/$IMG.out $D/$N.log $SEC > /dev/null 2> $D/$N.err; echo "run.sh rc=$?"
cut -c1-100 $D/$N.log | head -20
OC="$HOME"/xpack-openocd-0.12.0-7
CMDS=""; for i in $(seq 120); do CMDS="$CMDS -c 'echo \"S [mdw 0x400A1280 1]\"' -c 'sleep 25'"; done
eval python3 ../../../tools/frl/lock.py exec --serial MC110001 -- $OC/bin/openocd -s $OC/openocd/scripts -c "'gdb port disabled'" -c "'tcl port disabled'" -c "'telnet port disabled'" -f interface/xds110.cfg -c "'adapter serial MC110001'" -c "'adapter speed 2500'" -f target/ti_mspm0.cfg -c "'mspm0x.cpu configure -event examine-start {}'" -c init $CMDS -c shutdown > $D/$N-pin.raw 2>&1
python3 - "$D/$N-pin.raw" "$D/$N-pin.log" <<'PY'
import re, sys
o = open(sys.argv[1]).read()
v = [(int(m.group(1), 16) >> 22) & 1 for m in re.finditer(r"S 0x[0-9a-f]+: ([0-9a-f]{8})", o)]
print(len(v), "samples of PA22, changes", sum(a != b for a, b in zip(v, v[1:])), "levels", sorted(set(v)))
open(sys.argv[2], "w").write("".join(map(str, v)) + "\n")
PY
