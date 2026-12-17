#!/bin/bash
# Compile-only probes (no board): what cl2000 accepts. Output on stdout; logs/compile-probes.txt holds one run.
#   bash host/compile_probes.sh
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
CGT="$(python3 "$REPO/tools/frl/toolpath.py" c2000_cgt --path)" || exit 2
cd "$HERE" || exit 2; T="$(mktemp -d)"
cl() { "$CGT/bin/cl2000" -v28 -ml -mt --float_support=fpu32 --c11 -I"$CGT/include" --output_file="$T/o.obj" "$@" 2>&1 | grep -v "^$" | sed "s|$HERE/||g"; }
echo "cl2000 $("$CGT/bin/cl2000" --compiler_revision 2>&1 | head -1)"
echo "== packed attribute on a struct (tests/compile_probes/packed_attr.c)"; cl --abi=eabi -c tests/compile_probes/packed_attr.c
echo "== #pragma pack(1) (tests/compile_probes/pragma_pack.c)"; cl --abi=eabi -c tests/compile_probes/pragma_pack.c
echo "== sizeof(double) is 4 chars under --abi=eabi: WANT_DOUBLE_CHARS=4 (no output means it compiled)"; cl --abi=eabi --define=WANT_DOUBLE_CHARS=4 -c tests/compile_probes/double_abi.c
echo "== sizeof(double) is 2 chars under --abi=eabi: WANT_DOUBLE_CHARS=2 (an error means it is not)"; cl --abi=eabi --define=WANT_DOUBLE_CHARS=2 -c tests/compile_probes/double_abi.c
echo "== sizeof(double) is 2 chars under --abi=coffabi: WANT_DOUBLE_CHARS=2 (no output means it compiled)"; cl --abi=coffabi --define=WANT_DOUBLE_CHARS=2 -c tests/compile_probes/double_abi.c
echo "== uint8_t from <stdint.h> (tests/compile_probes/uint8_t.c)"; cl --abi=eabi -c tests/compile_probes/uint8_t.c
rm -rf "$T"
