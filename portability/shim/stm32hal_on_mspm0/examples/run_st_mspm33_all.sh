#!/bin/bash
# One pass over ST's example set on the LP-MSPM33C321A: flash each prebuilt image, capture the console, check the log. Back the board up first; the probe lock is the caller's.
#   PROBE=<serial> CONSOLE=<port> run_st_mspm33_all.sh <run number> [names...]
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; N="${1:?run number}"; shift; : "${PROBE:?}"; : "${CONSOLE:?}"; export RUN=1 PROBE CONSOLE
L="$HERE/logs/mspm33c321a"; mkdir -p "$L"
names=("$@"); [ ${#names[@]} -eq 0 ] && names=(g0_iotoggle g0_tim_timebase g0_hal_timebase g0_cm_systick g0_cm_modepriv g0_cm_procstack g0_cm_mpu g0_dma_flash2ram f4_uart_printf f4_hal_timebase_tim f4_rcc_clockconfig f4_iotoggle)
FAILED=0
for n in "${names[@]}"; do
  baud=115200; par=N; secs=11; export NOVERIFY=
  [ "$n" = f4_uart_printf ] && { baud=9600; par=O; secs=8; export NOVERIFY=1; }
  "$HERE/examples/run_st_mspm33.sh" run "st33_$n" "$secs" "$baud" "$par" "$L/st_$n-run$N.log" || { echo "RUN FAILED: $n" >&2; FAILED=1; continue; }
  grep -qE '^(fatal|Failed):' "$L/st_$n-run$N.log.flash" && { echo "FLASH FAILED: $n (see $L/st_$n-run$N.log.flash)" >&2; FAILED=1; continue; }
  python3 "$HERE/examples/check_logs_mspm33.py" "$L/st_$n-run$N.log" || FAILED=1
done
exit $FAILED
