#!/bin/bash
# One firmware update of the F2800137 over the probe's serial port.
#   PROBE=<probe serial> bash update.sh <boot table .txt> <log file> [extra fkhost.py options, e.g. --corrupt-chunk 3]
# 1. loads TI's flash kernel (out/kernel/flash_kernel.out) into RAM through the probe and starts it (no boot-mode switch is touched);
# 2. host/fkhost.py talks to it over the probe's serial port: erase, program, verify, run;
# Env: CMD (update, erase or verify; default update), PORT (default /dev/cu.usbmodem<probe serial>1), PY (a python with pyserial; default python3), KERNEL (default out/kernel/flash_kernel.out).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; PROBE="${PROBE:?set PROBE to the serial of your XDS110 probe (frl detect lists it)}"
PORT="${PORT:-/dev/cu.usbmodem${PROBE}1}"; PY="${PY:-python3}"; KERNEL="${KERNEL:-$HERE/out/kernel/flash_kernel.out}"
CCS="$(ls -d /Applications/ti/ccs*/ccs 2>/dev/null | tail -1)"; [ -n "${FRL_CCS:-}" ] && CCS="$FRL_CCS"
TABLE="$1"; LOG="$2"; shift 2
export FRL_PROBE="$PROBE"
for attempt in 1 2 3; do   # the kernel is loaded again if it never answered the autobaud character (exit code 5)
  for i in 1 2 3 4 5 6; do   # the debug server sometimes answers "Module Closed" on the first connect; a repeat works
    "$CCS/scripting/run.sh" "$HERE/host/kernel_load.js" "$KERNEL" > "$LOG.kernel" 2>&1 && grep -q "kernel running" "$LOG.kernel" && break
    sleep 5
  done
  grep -q "kernel running" "$LOG.kernel" || { echo "kernel did not start; see $LOG.kernel"; exit 2; }
  : > "$LOG"
  "$PY" "$HERE/host/fkhost.py" "$PORT" "${CMD:-update}" "$TABLE" --log "$LOG" "$@"; rc=$?
  [ $rc = 5 ] || exit $rc
  echo "attempt $attempt: no autobaud echo, loading the kernel again" | tee -a "$LOG.attempts"
done
exit 5
