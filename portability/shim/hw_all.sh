#!/bin/bash
# Run every shim example on the LP-MSPM0G3507 and keep the logs. Take the probe lock first (tools/frl/lock.py exec --serial <probe serial> -- ...)
# (set FRL_PROBE to the probe serial and FRL_PORT to its backchannel console, a /dev/cu.usbmodem... port)
# and back the board up (frl backup --board mspm0g3507 --probe <probe serial>). One flash per run, no erase-first writes.
#   [LOGDIR=<dir>] hw_all.sh <outdir>   builds into <outdir>, logs into $LOGDIR/mcuxpresso_on_mspm0 and $LOGDIR/fsp_on_mspm0
#   LOGDIR defaults to <outdir>/logs, never to the shipped logs/ folders (they are the recorded proof)
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; O="${1:?outdir}"; mkdir -p "$O"
H="python3 $HERE/hw_run.py"; rc=0
N="$HERE/mcuxpresso_on_mspm0"; F="$HERE/fsp_on_mspm0"
LOGDIR="${LOGDIR:-$O/logs}"; mkdir -p "$LOGDIR/$(basename "$N")" "$LOGDIR/$(basename "$F")"
run() { # <dir> <example> <log> <buildflags> <hw_run args...>
  local d="$1" ex="$2" log="$3" flags="$4"; shift 4
  OUT="$O/$(basename "$d")" bash "$d/build.sh" "$ex" $flags > "$O/build-$ex.txt" 2>&1 || { echo "BUILD FAIL $ex"; rc=1; return; }
  $H "$O/$(basename "$d")/$ex/$ex.out" "$LOGDIR/$(basename "$d")/$log" "$@" || { echo "RUN FAIL $ex"; rc=1; }
}
run "$N" gpio_led_output     gpio_led_output.log      ""                 --secs 6  --expect 'GPIO Driver example' --expect 'The LED is blinking'
run "$N" gpio_input_interrupt gpio_input_interrupt.log ""                --secs 6  --expect 'GPIO Driver example' --expect 'Press S2'
run "$N" lpuart_polling      lpuart_polling.log       ""                 --secs 8  --send 'hello' --expect 'Lpuart polling example' --expect 'characters\r\nhello'
run "$N" lpuart_interrupt    lpuart_interrupt.log     ""                 --secs 8  --send 'abc123' --expect 'interrupt example' --expect 'abc123'
run "$N" lpspi_loopback      lpspi_loopback.log       "-DFR_SPI_LOOPBACK" --secs 6 --expect 'LPSPI loopback test pass'
run "$N" lpi2c_read_accel_value_transfer lpi2c_read_accel_value_transfer.log "" --secs 8 --expect 'Read Accelerometer Value' --expect 'Do not find an accelerometer'
run "$F" sci_uart            sci_uart.log             ""                 --secs 9  --send '50\r' --send '500\r' --expect 'Invalid input. Input range is from 1 - 100'
run "$F" sci_spi             sci_spi.log              "-DFR_SPI_LOOPBACK -DFR_RTT_TO_UART0" --secs 6 --expect 'r_sci_spi' --expect 'Returned Error Code: 0x1b'
run "$F" iic_master          iic_master.log           "-DFR_RTT_TO_UART0" --secs 8 --expect 'r_iic_master'
exit $rc
