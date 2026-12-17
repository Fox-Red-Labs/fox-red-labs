#!/bin/bash
# run_proof.sh <probe serial> <python with pyserial> <BootCommander> : three proof runs (host/proof.py), logs in logs/run1.txt to run3.txt.
# Needs out/ built (build.sh), the bootloader flashed (flash.sh) and BootCommander built (host/build_host.sh). The board is left running the last image (a demo application); nothing here writes NONMAIN or erases the bootloader.
[ -n "${1:-}" ] && [ -n "${2:-}" ] && [ -n "${3:-}" ] || { echo "usage: run_proof.sh <probe serial> <python with pyserial> <BootCommander>" >&2; exit 2; }
HERE="$(cd "$(dirname "$0")" && pwd)"; cd "$HERE"
for n in 1 2 3; do "$2" -u host/proof.py --serial "$1" --images "${OUTDIR:-out}" --bootcommander "$3" > "logs/run$n.txt" 2>&1; tail -1 "logs/run$n.txt"; done
