#!/bin/bash
# Same set on any Linux board with docker, gcc, openssl, curl, flock. Run ON the board.
#   OUT=/root/sbc-out ./run_all.sh [sbcbench] [sevenzip16] [openssl] [stream] [compile]   (default: all five)
# Each step takes the shared board lock (LOCK, default /run/frl-heavy.lock), waits for load < 0.3,
# and logs load and SoC temperatures before and after (step.sh, guard.sh).
HERE=$(cd "$(dirname "$0")" && pwd); export OUT=${OUT:-$HERE/logs}; mkdir -p "$OUT"
steps=${*:-"sbcbench sevenzip16 openssl stream compile"}
{
  echo "date $(date -u +%FT%TZ)"; uname -a; grep -m1 -i "model name\|Features" /proc/cpuinfo; nproc
  grep -E "MemTotal" /proc/meminfo; gcc --version | head -1; openssl version
  ls /sys/devices/system/cpu/cpu0/cpufreq 2>&1 | head -3
  for z in /sys/class/thermal/thermal_zone*; do echo "$z $(cat $z/type) $(cat $z/temp)"; done
} > "$OUT/system.log" 2>&1
for s in $steps; do
  "$HERE/step.sh" "$s" "$HERE/$s.sh" > "$OUT/$s.log" 2>&1
  echo "$s done, rc=$?"
done
