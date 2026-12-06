#!/bin/bash
# Three runs of the host script against the board: ports/ft8-lib/host/run3.sh <probe serial> <scratch dir> <python with pyserial and numpy>
# Builds the Mac reference with the image's configuration, then writes logs/host-run1.txt .. host-run3.txt. The board must hold the image from build.sh.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; SER="$1"; S="$2"; PY="${3:-python3}"
"$HERE/build_ref.sh" "$S/ref_main" || exit 1
for i in 1 2 3; do
  "$PY" "$HERE/ft8_host.py" --serial "$SER" --ref "$S/ref_main" --scratch "$S" --tag "run$i" > "$HERE/../logs/host-run$i.txt" 2>&1
  tail -1 "$HERE/../logs/host-run$i.txt"
done
