#!/bin/bash
# Build the configuration ladder (build only, no board): one size line per variant, written to <out file>.
#   ports/mrubyc/host/ladder.sh <scratch dir> <out file>
S="$1"; F="$2"; B="$(cd "$(dirname "$0")/.." && pwd)/build.sh"; : > "$F"
v() { name="$1"; shift; env OUT="$S/ladder-$name" "$@" "$B" 2>&1 | grep "^mspm0l2228" | sed "s/^mspm0l2228 mrubyc/$name:/" >> "$F"; }
v default
v int64 INT64=1
v float32 FLOAT=1
v nofloat FLOAT=0 MATH=0
v nomath MATH=0
v O2 OPT=-O2
v O1 OPT=-O1
v debugmarks NDEBUG=0
v prof PROF=1
