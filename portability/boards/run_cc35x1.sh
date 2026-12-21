#!/bin/bash
# Written 2026-12-20. RUN that day on the board: the FFT image and the room-occupancy O3 image, one run each.
# Program one signed image onto the LP-EM-CC35X1 with the SimpleLink Wi-Fi Toolbox and capture what it prints on the application UART.
#   FRL_PROBE=<your probe's serial> ./run_cc35x1.sh <tool_settings.json> <log prefix> [runs=1] [seconds per run=60]
# <tool_settings.json> is the one a build writes under .../freertos/ticlang/toolbox/ (cc35x1/occ/build.sh, cc35x1/bench/speed/build_fft.sh).
# WHAT IT DOES TO THE BOARD: each run writes the signed image into the board's external flash (Toolbox `programming`, primary slots only; it
# runs no erase of the whole flash, no activation and no fuse command) and then resets the board with xds110reset. The board cannot be read
# back, so nothing here backs it up or restores it: keep your own signed bundle, and restore it as cc35x1/AGENTS.md describes. If the
# board stays silent after a program that followed the Wi-Fi CSI program, a `full_flash_erase` is needed first (see cc35x1/FAQ.md): this
# script does not run it. The image must not start the Wi-Fi radio: these ones are copies of TI's drivers/uart2echo example.
# Output: <log prefix>.run<k>.txt (the serial text) and <log prefix>.run<k>.program.txt (the Toolbox's output).
# Tools: the Toolbox, found as `tools/frl/toolpath.py wifi_toolbox`; xds110reset from the CCStudio folder next to the compiler (FRL_XDS110RESET
# names another). Serial port: FRL_PORT, else /dev/cu.usbmodem<probe serial>1. The probe serial must be in FRL_PROBE; nothing starts without it.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; TP="$REPO/tools/frl/toolpath.py"
TS="${1:?tool_settings.json}"; P="${2:?log prefix}"; N="${3:-1}"; SECS="${4:-60}"
[ -n "${FRL_PROBE:-}" ] || { echo "set FRL_PROBE=<probe serial> (python3 tools/frl/frl.py detect lists it)"; exit 2; }
[ -f "$TS" ] || { echo "no $TS"; exit 2; }
TB="$(python3 "$TP" wifi_toolbox --path)" || exit 2
RST="${FRL_XDS110RESET:-}"
if [ -z "$RST" ]; then CCS="$(cd "$(python3 "$TP" ticlang --version 5.1.1.LTS --path)/../../.." && pwd)"; RST="$CCS/ccs_base/common/uscif/xds110/xds110reset"; fi
[ -x "$RST" ] || { echo "no xds110reset at $RST: set FRL_XDS110RESET"; exit 2; }
DEV="${FRL_PORT:-/dev/cu.usbmodem${FRL_PROBE}1}"; [ -e "$DEV" ] || { echo "no serial port at $DEV: set FRL_PORT"; exit 2; }
case "$TS" in /*) ;; *) TS="$PWD/$TS";; esac
grep -q '"/' "$TS" || { echo "$TS holds relative paths: the Toolbox needs absolute ones (rebuild with an absolute build folder)"; exit 2; }
mkdir -p "$(dirname "$P")"
for k in $(seq 1 "$N"); do
  if ! ( cd "$TB" && ./simplelink-wifi-toolbox programmer -i XDS110 -param1 "$FRL_PROBE" programming --tool_settings "$TS" ) > "$P.run$k.program.txt" 2>&1; then
    tail -5 "$P.run$k.program.txt"; echo "run $k: programming failed (the board may still run older firmware)"; continue
  fi
  python3 "$REPO/cc35x1/sweep/ser.py" "$DEV" 115200 "$SECS" > "$P.run$k.txt" 2>/dev/null &
  L=$!; sleep 1; "$RST" -s "$FRL_PROBE" > /dev/null 2>&1; wait $L
  echo "run $k: $(wc -c < "$P.run$k.txt" | tr -d ' ') bytes in $P.run$k.txt"
done
