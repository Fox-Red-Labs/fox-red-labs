#!/bin/bash
# Builds ST's own power and RTC examples (STM32CubeG0, NUCLEO-G071RB), unchanged, for the LP-MSPM0L2228 and runs them.
#   run_st_l2228.sh <STM32CubeG0 folder> <run number> [example names...]     (back the board up first; the probe lock is the caller's)
# -DFR_TRACE_BSP prints each BSP_LED_* call and -DFR_TRACE_LP each low-power entry and wake with the RTC seconds; -DFR_LP_AUTOWAKE_S=3 wakes every
# sleep by itself after three RTC ticks (ST's examples wait for a button). PROBE and CONSOLE come from the environment.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; . "$HERE/runlib.sh"; C="${1:?STM32CubeG0 folder}"; N="${2:?run number}"; shift 2
OUTROOT="${OUT:-$HERE/out}"; export BOARD=mspm0l2228
EX="$C/Projects/NUCLEO-G071RB/Examples"; LOGS="$HERE/logs/mspm0l2228"; mkdir -p "$LOGS"
dir_of() { case "$1" in pwr_sleep) echo PWR/PWR_SLEEP;; pwr_standby) echo PWR/PWR_STANDBY;; pwr_lpsleep) echo PWR/PWR_LPSLEEP;; rtc_alarm) echo RTC/RTC_Alarm;; rtc_calendar) echo RTC/RTC_Calendar;; rtc_timestamp) echo RTC/RTC_TimeStamp;; esac; }
secs_of() { case "$1" in pwr_sleep|pwr_lpsleep) echo 45;; pwr_standby) echo 80;; rtc_alarm|rtc_timestamp|rtc_calendar) echo 70;; *) echo 70;; esac; }
names=("$@"); [ ${#names[@]} -eq 0 ] && names=(pwr_sleep pwr_standby pwr_lpsleep rtc_alarm rtc_calendar rtc_timestamp)
for n in "${names[@]}"; do
  d="$EX/$(dir_of "$n")"; src=("$d/Src/main.c" "$d/Src/stm32g0xx_hal_msp.c" "$d/Src/stm32g0xx_it.c")
  OUT="$OUTROOT" build_or_die "st_$n" "$HERE/boards/mspm0l2228/selftest.syscfg" "${src[@]}" "-I$d/Inc" -DSTM32G071xx -DUSE_HAL_DRIVER -DFR_TRACE_BSP -DFR_TRACE_LP -DFR_LP_AUTOWAKE_S=3
  python3 "$HERE/../../../tools/preflight_image.py" mspm0l2228 "$OUTROOT/st_$n/st_$n.out" | tail -1
  run_or_die "$PROBE" "$OUTROOT/st_$n/st_$n.out" "$LOGS/st_$n-run$N.log" "$(secs_of "$n")"
  case "$n" in rtc_*)   # these examples print nothing: read ST's own aShowTime string out of RAM twice, 3 s apart, with the debugger
    addr=$(grep -m1 -E "^[0-9a-f]{8} +aShowTime *$" "$OUTROOT/st_$n/st_$n.map" | awk '{print $1}'); [ -n "$addr" ] || { echo "aShowTime not in the map of st_$n" >&2; exit 1; }
    for k in 1 2; do python3 "$HERE/../../../tools/frl/lock.py" exec --serial "$PROBE" -- env PROBE_SERIAL="$PROBE" "$HERE/../../../mspm0l2228/bench/dsread.sh" "0x$addr" 4 2>&1 | python3 -c "import sys,re; w=re.findall(r'[0-9a-fA-F]{8}',sys.stdin.read()); print('aShowTime@0x$addr words', w[:4], repr(bytes.fromhex(''.join(x[6:8]+x[4:6]+x[2:4]+x[0:2] for x in w[:4])).split(b'\\0')[0]))" >> "$LOGS/st_$n-run$N.log"; sleep 1; done;; esac
  echo "$n run $N: $(grep -c . "$LOGS/st_$n-run$N.log") lines"
done
