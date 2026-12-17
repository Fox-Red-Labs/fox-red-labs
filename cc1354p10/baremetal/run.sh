#!/bin/bash
# Build one variant of the bare-metal CC1354P10 benchmark, load it with CCStudio scripting (no power
# cycle needed on this board), and capture the serial report until "BENCH DONE" or 240 s.
#   ./run.sh O3 | Oz
# Needs: your board's XDS110 serial (FRL_PROBE=<probe serial>, or FRL_PORT for the serial port), the SimpleLink CC13xx CC26xx SDK, SysConfig,
# TI Arm Clang and CCStudio's Python scripting, found by `python3 tools/frl/frl.py detect` and the install table (FRL_F2_SDK, FRL_SYSCONFIG,
# FRL_TICLANG, FRL_CCS_SCRIPTING name other places).
# Not yet proven on its board since the tool lookup was added (2026-12-14); the stored logs are from before.
set -uo pipefail
VAR="${1:-O3}"; HERE="$(cd "$(dirname "$0")" && pwd)"; B="$HERE/build-$VAR"; mkdir -p "$B" "$HERE/results"
REPO="$(cd "$HERE/../.." && pwd)"
PORT="${FRL_PORT:-$(python3 "$REPO/tools/frl/labport.py" port cc1354p10)}"
[ -n "$PORT" ] || { echo "no serial port: set FRL_PORT=/dev/cu.usbmodem<probe serial>1 or FRL_PROBE=<probe serial>"; exit 2; }
# Tools found the way frl finds them; a missing one stops with its download page.
TP="python3 $REPO/tools/frl/toolpath.py"
SDK="$($TP f2_sdk --version 8.33.00.16 --path)" || exit 2
SYSCFG="$($TP sysconfig --version 1.26.3)" || exit 2
CGT="$($TP ticlang --version 5.1.1.LTS --path)" || exit 2
CCSRUN="$(dirname "$($TP ccs_scripting)")/python/run.sh"   # CCStudio's Python scripting runner, next to the JavaScript one
[ -x "$CCSRUN" ] || { echo "CCStudio's Python scripting is missing ($CCSRUN): install CCStudio 20 or later (https://www.ti.com/tool/CCSTUDIO) or set FRL_CCS_SCRIPTING"; exit 2; }
echo "SDK $SDK | SysConfig $SYSCFG | compiler $CGT | CCS scripting $CCSRUN"
make -C "$B" -f ../makefile OPT="-$VAR" SIMPLELINK_CC13XX_CC26XX_SDK_INSTALL_DIR="$SDK" \
  SYSCONFIG_TOOL="$SYSCFG" TICLANG_ARMCOMPILER="$CGT" \
  > "$HERE/results/build-$VAR.txt" 2>&1 || { tail -20 "$HERE/results/build-$VAR.txt"; exit 1; }
python3 - "$HERE/results/run-$VAR.txt" "$PORT" <<'PY' &
import os, select, sys, termios, time
fd = os.open(sys.argv[2], os.O_RDONLY | os.O_NONBLOCK | os.O_NOCTTY)
a = termios.tcgetattr(fd); a[4] = a[5] = termios.B115200; a[2] |= termios.CREAD | termios.CLOCAL; a[3] = 0
termios.tcsetattr(fd, termios.TCSANOW, a); termios.tcflush(fd, termios.TCIFLUSH)
buf, end = b"", time.time() + 240
while time.time() < end and b"BENCH DONE" not in buf:
    r, _, _ = select.select([fd], [], [], 0.2)
    if r: buf += os.read(fd, 4096)
open(sys.argv[1], "wb").write(buf)
PY
L=$!; sleep 1
"$CCSRUN" "$HERE/../tools/ccs_load_run.py" "$B/bench.out" > "$HERE/results/load-$VAR.txt" 2>&1
wait $L
# Guard: the board must print the flags we built. A failed load leaves the previous image running and
# it prints its own report (seen 2026-10-06: an "-Oz" run that was really the -O3 image).
grep -q "Compiler flags   : -$VAR " "$HERE/results/run-$VAR.txt" || { echo "WRONG IMAGE: the board did not print -$VAR. Discard this run."; exit 3; }
tr -d '\r' < "$HERE/results/run-$VAR.txt"
