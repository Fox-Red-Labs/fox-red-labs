#!/bin/bash
# Mac builds of libopus 1.5.2 (upstream/opus, from fetch.sh) for the clips and the reference decodes: float (opus_float) and fixed with the 32-bit multiply macros the board build uses (opus_fixed32).
set -e
HERE="$(cd "$(dirname "$0")/.." && pwd)"; O="$HERE/upstream/opus"
OUT="$HERE/build/host"; mkdir -p "$OUT"; . "$HERE/opus_sources.sh"
FL="-ffp-contract=off -fno-vectorize -fno-slp-vectorize -DHAVE_CONFIG_H -include $HERE/src/opuscfg/config.h"
INC="-I$HERE/src/opuscfg -I$O/include -I$O/celt -I$O/silk -I$O/src"
cc -O2 $FL -DOPUS_PORT_FLOAT $INC -I$O/silk/float $(srcs float) "$HERE/host/opus_tool.c" -lm -o "$OUT/opus_float"
C="$OUT/opus-int64-0"; rm -rf "$C"; mkdir -p "$C"; cp -R "$O/include" "$O/celt" "$O/silk" "$O/src" "$C/"
sed -i '' 's/^#define OPUS_FAST_INT64 1/#define OPUS_FAST_INT64 0/' "$C/celt/arch.h"
INC2="-I$HERE/src/opuscfg -I$C/include -I$C/celt -I$C/silk -I$C/src"
cc -O2 $FL -DOPUS_PORT_FIXED $INC2 -I$C/silk/fixed $(srcs fixed | sed "s#$O#$C#") "$HERE/host/opus_tool.c" -lm -o "$OUT/opus_fixed32"
ls -la "$OUT"/opus_*
