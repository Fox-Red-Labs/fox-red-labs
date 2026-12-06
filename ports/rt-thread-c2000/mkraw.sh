#!/bin/bash
# usage: mkraw.sh <outdir>   -> <outdir>/rtt-raw.bin (256 kB flash image from rtt.out); same method as ports/ulisp/boards/f2800137/mkraw.sh
REPO="$(cd "$(dirname "$0")/../.." && pwd)"; CGT="$(python3 "$REPO/tools/frl/toolpath.py" c2000_cgt --path)" || exit 2
cd "$1"; "$CGT"/bin/hex2000 rtt.out --ti_txt --memwidth=16 --romwidth=16 -o rtt.txt >/dev/null 2>&1
python3 - <<'PY'
img=bytearray(b'\xff'*262144); a=0
for l in open('rtt.txt'):
    l=l.strip()
    if l.startswith('@'): a=int(l[1:],16)-0x100000
    elif l and not l.startswith('q'):
        for b in l.split(): img[a]=int(b,16); a+=1
open('rtt-raw.bin','wb').write(img)
PY
