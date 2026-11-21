#!/bin/bash
# Re-run uart_echo with a typed line and check the PWM example's registers. Under the probe lock.  run_extra.sh <outdir>
HERE="$(cd "$(dirname "$0")" && pwd)"; O="$1"
for e in uart_echo pwm_reload_interrupt; do OUT="$O" bash "$HERE/build.sh" $e > /dev/null 2>&1 || echo "BUILD FAIL $e"; done
python3 "$HERE/../hw_run.py" "$O/uart_echo/uart_echo.out" "$HERE/logs/uart_echo.log" --secs 6 --send 'abc123' --expect 'Enter text: ' --expect 'abc123'
python3 "$HERE/../hw_run.py" "$O/pwm_reload_interrupt/pwm_reload_interrupt.out" "$HERE/logs/pwm_reload_interrupt.log" --secs 4 --expect 'PWM ->' --expect 'Generating PWM on PWM0'
python3 "$HERE/pwm_check.py" "$HERE/logs/pwm_registers.log"
