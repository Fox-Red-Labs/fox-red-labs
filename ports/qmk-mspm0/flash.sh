#!/bin/bash
# flash.sh <image.elf> <probe serial>: pad the image to a multiple of 16 bytes (DSLite's flash loader writes 64-bit words and refuses a length that is not a multiple of 8),
# write it as a raw binary at 0x0, verify and start it (main flash only, no mass erase, NONMAIN never written).
[ -f "${1:-}" ] && [ -n "${2:-}" ] || { echo "usage: flash.sh <image.elf> <probe serial>" >&2; exit 2; }
HERE="$(cd "$(dirname "$0")" && pwd)"
DSLITE="${DSLITE:?set DSLITE to the UniFlash dslite.sh (version 9.6.0 was used)}"
OBJCOPY="${OBJCOPY:?set OBJCOPY to arm-none-eabi-objcopy (GNU Tools for STM32 14.3.rel1 was used)}"
TMP="$(mktemp -d -t g5187)"; trap 'rm -rf "$TMP"' EXIT
"$OBJCOPY" -O binary "$1" "$TMP/img.bin" && python3 - "$TMP/img.bin" <<'PY'
import sys
p = sys.argv[1]; d = open(p, "rb").read()
open(p, "wb").write(d + b"\xff" * (-len(d) % 16))
PY
sed -E "s/MG0[0-9]{5}/$2/g" "$HERE"/../../mspm0g5187/MSPM0G5187_*.ccxml > "$TMP/t.ccxml"
"$DSLITE" --mode flash -c "$TMP/t.ccxml" -e -f -v -u "$TMP/img.bin,0x0" 2>&1 | grep -E "verification|Failed|rror|Success"
