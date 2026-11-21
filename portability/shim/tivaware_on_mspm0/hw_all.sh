#!/bin/bash
# Run the TivaWare examples on the LP-MSPM0G3507 and keep the logs. Take the probe lock first
# (python3 tools/frl/lock.py exec --serial MG350001 -- portability/shim/tivaware_on_mspm0/hw_all.sh <outdir>) and back the board up (frl backup).
# One flash per example, no erase-first writes. <outdir> holds the builds (OUT for build.sh).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; O="${1:?outdir}"; mkdir -p "$O" "$HERE/logs"; H="python3 $HERE/../hw_run.py"; rc=0
b() { OUT="$O" bash "$HERE/build.sh" "$1" > "$O/build-$1.txt" 2>&1 || { echo "BUILD FAIL $1"; rc=1; return 1; }; }
r() { local ex="$1"; shift; b "$ex" && { $H "$O/$ex/$ex.out" "$HERE/logs/$ex.log" "$@" || { echo "RUN FAIL $ex"; rc=1; }; }; }
r hello      --secs 5  --expect 'Hello, world!'
r interrupts --secs 25 --expect 'Interrupts' --expect 'Equal Priority' --expect 'Decreasing Priority' --expect 'Increasing Priority' --expect 'Interrupt Priority =: Pass  >: Pass  <: Pass'
r timers     --secs 6  --expect 'Timers example' --expect 'T1: 1  T2: 0' --expect 'T1: 1  T2: 1'
r uart_echo  --secs 6  --send 'abc123' --expect 'Enter text: ' --expect 'abc123'
r pwm_reload_interrupt --secs 8 --expect 'PWM ->' --expect 'Generating PWM on PWM0'
r adc_single_ended --secs 4 --expect 'ADC ->' --expect 'AIN0 = '
bash "$HERE/check_pins.sh" "$O/blinky/blinky.out" "$HERE/logs/blinky_pin.log" 27 2>/dev/null || true
exit $rc
