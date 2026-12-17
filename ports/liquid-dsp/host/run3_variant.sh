#!/bin/bash
# Three runs of a variant image against the Mac build: ports/liquid-dsp/host/run3_variant.sh <variant> <probe serial> <scratch dir> <python with pyserial>
# <variant> is sp, fast or default; writes logs/host-<variant>-run1.txt .. run3.txt. The board must hold that variant's image (flash.sh).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; V="$1"; SER="$2"; S="$3"; PY="${4:-python3}"
[ -x "$S/ld_ref" ] || "$HERE/build_ref.sh" "$S/ld_ref" || exit 1
for i in 1 2 3; do
  "$PY" -u "$HERE/ld_host.py" --serial "$SER" --ref "$S/ld_ref" --tag "$V-run$i" > "$HERE/../logs/host-$V-run$i.txt" 2>&1
  tail -1 "$HERE/../logs/host-$V-run$i.txt"
done
