#!/bin/bash
# usage: mkraw.sh <outdir>   -> <outdir>/nanopb-raw.bin (256 kB flash image from nanopb.out)
CGT="${FRL_C2000_CGT:-$(ls -d /Applications/ti/ccs*/ccs/tools/compiler/ti-cgt-c2000_* 2>/dev/null | tail -1)}"; [ -x "$CGT/bin/hex2000" ] || { echo "hex2000 not found: set FRL_C2000_CGT"; exit 2; }
cd "$1"; "$CGT"/bin/hex2000 nanopb.out --ti_txt --memwidth=16 --romwidth=16 -o nanopb.txt >/dev/null 2>&1
python3 - <<'PY'
img=bytearray(b'\xff'*262144); a=0
for l in open('nanopb.txt'):
    l=l.strip()
    if l.startswith('@'): a=int(l[1:],16)-0x100000
    elif l and not l.startswith('q'):
        for b in l.split(): img[a]=int(b,16); a+=1
open('nanopb-raw.bin','wb').write(img)
PY
