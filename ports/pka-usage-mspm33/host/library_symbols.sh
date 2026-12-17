#!/bin/bash
# Count the DriverLib PKA calls each curve object of TI's crypto library leaves undefined, and which objects a linked image pulls in.
#   host/library_symbols.sh [map file ...]      writes to stdout; reads files only
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"
A="$SDK/source/ti/crypto/lib/ticlang/m33/mspm33c321x/cryptolib.a"
for o in ECCSW.o ECCHW.o; do
  n=$("$CC/bin/tiarmnm" "$A" 2>/dev/null | awk -v o="$o:" '$0==o{f=1;next} /\.o:$/{f=0} f' | grep -c 'U DL_PKA')
  echo "$o: $n undefined DL_PKA calls"
done
for m in "$@"; do
  echo "$(basename "$(dirname "$(dirname "$m")")"): ECCHW.o lines $(grep -c 'ECCHW.o' "$m"), ECCSW.o lines $(grep -c 'ECCSW.o' "$m")"
done
