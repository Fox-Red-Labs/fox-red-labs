#!/bin/bash
# run_proof.sh <probe serial> <python with pyserial> : three proof runs, then the reset test, logs in logs/. Needs the bootloader flashed (flash.sh) and out/ built (build.sh).
# The scripts are the AM13 port's, run through host/mspm0_host.py (it swaps in the G5187 reset). The board is left running the last image; nothing here writes NONMAIN or erases the bootloader.
[ -n "${1:-}" ] && [ -n "${2:-}" ] || { echo "usage: run_proof.sh <probe serial> <python with pyserial>" >&2; exit 2; }
HERE="$(cd "$(dirname "$0")" && pwd)"; cd "$HERE"
for n in 1 2 3; do "$2" -u host/mspm0_host.py proof.py --serial "$1" --images out > "logs/run$n.txt" 2>&1; tail -1 "logs/run$n.txt"; done
KEEP_CONSOLE=1 "$2" -u host/mspm0_host.py reset_test.py --serial "$1" --images out/big --uniform 14 --start 4 --end 10 --seed 1 > logs/reset-test.txt 2>&1; tail -1 logs/reset-test.txt
