#!/bin/bash
# mkhex.sh <zephyr.bin> <out.hex>: pad to 16 bytes with 0xFF (DSLite writes 128-bit words) and place at 0x10000000.
set -euo pipefail
OC="${OBJCOPY:-/Volumes/Seagate/zephyr-ti-night/tc/arm-zephyr-eabi/bin/arm-zephyr-eabi-objcopy}"
P="$2.pad.bin"; cp "$1" "$P"
python3 - "$P" <<'PY'
import sys; p=sys.argv[1]; d=open(p,'rb').read(); d+=b'\xff'*(-len(d)%16); open(p,'wb').write(d)
PY
"$OC" -I binary -O ihex --change-addresses 0x10000000 "$P" "$2"
