#!/bin/bash
# usage: mkraw.sh <outdir>   -> <outdir>/modbus-raw.bin (256 kB flash image from modbus.out)
REPO="$(cd "$(dirname "$0")/../.." && pwd)"; CGT="$(python3 "$REPO/tools/frl/toolpath.py" c2000_cgt --path)" || exit 2
cd "$1"; "$CGT"/bin/hex2000 modbus.out --ti_txt --memwidth=16 --romwidth=16 -o modbus.txt >/dev/null 2>&1
python3 - <<'PY'
img=bytearray(b'\xff'*262144); a=0
for l in open('modbus.txt'):
    l=l.strip()
    if l.startswith('@'): a=int(l[1:],16)-0x100000
    elif l and not l.startswith('q'):
        for b in l.split(): img[a]=int(b,16); a+=1
open('modbus-raw.bin','wb').write(img)
PY
