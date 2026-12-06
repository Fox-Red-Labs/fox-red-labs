#!/bin/bash
# Three runs against the fixed-point image: ports/speex/host/run3.sh <probe serial> <scratch dir> <python with pyserial, numpy, scipy>
# Builds the Mac reference, writes logs/host-run1.txt .. host-run3.txt. The board must hold the image from build.sh (MODE=fixed).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; SER="$1"; S="$2"; PY="${3:-python3}"
"$HERE/build_ref.sh" "$S/ref_fixed" fixed || exit 1
for i in 1 2 3; do
  "$PY" -u "$HERE/speex_host.py" --serial "$SER" --ref "$S/ref_fixed" --scratch "$S" --tag "run$i" --grid-frames 40 > "$HERE/../logs/host-run$i.txt" 2>&1
  tail -1 "$HERE/../logs/host-run$i.txt"
done
