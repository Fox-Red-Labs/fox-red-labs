#!/bin/bash
# usage: mkraw.sh <build folder>   -> <build folder>/unity-raw.bin (256 kB main-flash image from unity.out; 0xFF where nothing is written)
REPO="$(cd "$(dirname "$0")/../.." && pwd)"; CGT="$(python3 "$REPO/tools/frl/toolpath.py" c2000_cgt --path)" || exit 2
cd "$1" || exit 2; "$CGT"/bin/hex2000 unity.out --ti_txt --memwidth=16 --romwidth=16 -o unity.txt >/dev/null 2>&1
python3 - <<'PY'
img = bytearray(b'\xff' * 262144); a = 0
for l in open('unity.txt'):
    l = l.strip()
    if l.startswith('@'): a = int(l[1:], 16) - 0x100000        # ti-txt addresses are bytes: word 0x80000 is byte 0x100000
    elif l and not l.startswith('q'):
        for b in l.split():
            img[a] = int(b, 16); a += 1
open('unity-raw.bin', 'wb').write(img)
PY
