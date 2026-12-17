#!/bin/bash
# Three runs: ports/liquid-dsp/host/run3.sh <probe serial> <scratch dir> <python with pyserial>
# Builds the Mac reference, then writes logs/host-run1.txt .. host-run3.txt. The board must hold the image from build.sh.
# Runs 2 and 3 first reset the chip with xds110reset (the board starts the image again from power-up state of the program).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; SER="$1"; S="$2"; PY="${3:-python3}"
"$HERE/build_ref.sh" "$S/ld_ref" || exit 1
for i in 1 2 3; do
  "$PY" -u "$HERE/ld_host.py" --serial "$SER" --ref "$S/ld_ref" --tag "run$i" > "$HERE/../logs/host-run$i.txt" 2>&1
  tail -1 "$HERE/../logs/host-run$i.txt"
done
