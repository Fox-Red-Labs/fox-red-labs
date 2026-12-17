#!/bin/bash
# Writes one binary into main flash at an address, erasing only the 2 kB sectors it covers (no mass erase, no NONMAIN write), with CRC verify.
#   host/flash.sh <probe serial> <file.bin> <address, hex, in main flash>
set -eu
SER="$1"; BIN="$2"; ADDR="$3"
HERE="$(cd "$(dirname "$0")" && pwd)"; T="$HERE/../out/run-$SER"; mkdir -p "$T"; CCX="$HERE/MSPM33C321A_$SER.ccxml"
DS="${DSLITE:-$(ls /Applications/ti/ccs*/ccs/ccs_base/DebugServer/bin/DSLite 2>/dev/null | tail -1)}"
[ -x "$DS" ] || { echo "DSLite not found: set DSLITE" >&2; exit 2; }
sed -e "s/@SERIAL@/$SER/g" "$HERE/target.ccxml.template" > "$CCX"
python3 - "$BIN" "$ADDR" "$T/image.hex" <<'PY'
import sys
data = open(sys.argv[1], 'rb').read(); base = int(sys.argv[2], 16)
if data.endswith(b'\xff' * 16):                    # drop erased tail (the padded slot images are mostly 0xFF)
    pass
def rec(addr, typ, payload):
    b = bytes([len(payload), (addr >> 8) & 255, addr & 255, typ]) + payload
    return ':' + (b + bytes([(-sum(b)) & 255])).hex().upper()
out = []; last_upper = None
for off in range(0, len(data), 16):
    chunk = data[off:off + 16]
    if chunk == b'\xff' * len(chunk): continue
    a = base + off
    if a >> 16 != last_upper:
        last_upper = a >> 16; out.append(rec(0, 4, bytes([last_upper >> 8, last_upper & 255])))
    out.append(rec(a & 0xFFFF, 0, chunk))
out.append(':00000001FF')
open(sys.argv[3], 'w').write('\n'.join(out) + '\n')
PY
SIZE=$(stat -f %z "$BIN" 2>/dev/null || stat -c %s "$BIN")
START=$((ADDR - 0x10000000)); END=$((START + SIZE - 1))   # the erase range is an offset from the start of main flash
"$DS" flash -c "$CCX" \
  -s FlashEraseSelection="Erase MAIN memory sectors by range (specify below)" \
  -s FlashEraseSectorsStartAddress="$(printf '%x' $START)" -s FlashEraseSectorsEndAddress="$(printf '%x' $END)" \
  -f -v "$T/image.hex"
