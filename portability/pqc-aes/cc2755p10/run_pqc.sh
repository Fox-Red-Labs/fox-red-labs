#!/bin/bash
# Flash a build_pqc.sh image to the LP-EM-CC2755P10 and capture its report from the backchannel UART, N times.
#   FRL_PROBE=<your probe's serial> ./run_pqc.sh <image folder> <log prefix> [runs=3]
# <image folder> is build_pqc.sh's output (for example out/pqc-O3). See ../common/run_uart.sh for the files it writes.
# Builds, not run from this copy.
exec "$(cd "$(dirname "$0")" && pwd)/../common/run_uart.sh" cc2755p10 "${1:?image folder}" "${2:?log prefix}" "${3:-3}"
