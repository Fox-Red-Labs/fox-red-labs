#!/bin/bash
# Signs the test images (out/img): v1 for the primary slot, v2 for the secondary slot, v2 with one flipped bit, v2 signed with the wrong key.
# Needs IMGTOOL (see build.sh) and out/keys. Every file is padded to the 128 kB slot with the MCUboot trailer, marked confirmed.
set -eu
HERE="$(cd "$(dirname "$0")/.." && pwd)"; O="$HERE/out"; I="$O/img"; mkdir -p "$I"
sign() { # $1 key $2 version $3 in $4 out
  $IMGTOOL sign --key "$O/keys/$1" --header-size 0x200 --align 8 --slot-size 0x20000 --version "$2" --pad-header --pad --confirm "$3" "$4" >/dev/null; }
sign TEST-KEY-A.pem 1.0.0 "$O/app1/app.bin" "$I/v1.bin"
sign TEST-KEY-A.pem 2.0.0 "$O/app2/app.bin" "$I/v2.bin"
sign TEST-KEY-B-wrong.pem 2.0.0 "$O/app2/app.bin" "$I/v2-wrongkey.bin"
python3 - "$I/v2.bin" "$I/v2-bitflip.bin" <<'PY'
import sys
d=bytearray(open(sys.argv[1],'rb').read()); d[0x1000]^=0x01   # one bit, inside the hashed image body
open(sys.argv[2],'wb').write(d)
PY
ls -l "$I"
