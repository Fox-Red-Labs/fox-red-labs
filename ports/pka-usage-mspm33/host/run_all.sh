#!/bin/bash
# Flash each of the four builds three times and read the result struct `xr` back over the probe. One log per variant and run in logs/.
#   host/run_all.sh <probe serial> <build dir>        (build dir from build.sh)
SER="$1"; B="$2"; HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
for v in sign-on sign-off ecdh-on ecdh-off; do
  for n in 1 2 3; do
    L="$HERE/logs/$v-run$n.txt"
    case $v in sign-*) N=20;; *) N=40;; esac
    python3 "$REPO/mspm33c321a/tools/run_image.py" "$B/$v/ticlang/ec_ecdsa_p256_sign.out" 25 "xr:$N" --serial "$SER" > "$L" 2>&1
    echo "$v run$n: $(tail -1 "$L" | cut -c1-200)"
    sleep 2
  done
done
