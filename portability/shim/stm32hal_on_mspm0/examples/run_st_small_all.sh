#!/bin/bash
# Three runs each of ST's UART_Printf and TIM_TimeBase (the others are in run_st_small_more.sh) on one small board (back it up first; the probe lock is the caller's).
#   run_st_small_all.sh <board> <probe> <console port>
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; B="$1"; P="$2"; CON="$3"; S="${B#mspm0}"; export BOARD="$B" PROBE="$P" CONSOLE="$CON"
mkdir -p "$HERE/logs/$B"; cd "$HERE"
for n in 1 2 3; do
  BAUD=9600 PARITY=O NOVERIFY=1 ./run.sh out/st_uart_printf-$S/st_uart_printf-$S.out logs/$B/st_uart_printf-run$n.log 8 > /dev/null || { echo "RUN FAILED: st_uart_printf run $n (see its .flash)" >&2; exit 1; }
  BAUD=115200 PARITY=N ./run.sh out/st_tim_timebase-$S/st_tim_timebase-$S.out logs/$B/st_tim_timebase-run$n.log 20 > /dev/null || { echo "RUN FAILED: st_tim_timebase run $n (see its .flash)" >&2; exit 1; }
done
