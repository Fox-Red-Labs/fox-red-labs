#!/bin/bash
# Fetch the upstream sources into upstream/ by exact commit (nothing from them is kept in this folder). Needs git, curl and network.
# Each commit is checked after the fetch; the RNNoise weight file is checked against its SHA-256. SOURCE.md lists the same pins.
# The CMSIS-DSP library is not fetched: it comes from the MCU+ SDK install (see README.md).
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; U="$HERE/upstream"; mkdir -p "$U"
get() {  # get <folder> <url> <full commit>
  local d="$U/$1"
  if [ -d "$d/.git" ] && [ "$(git -C "$d" rev-parse HEAD)" = "$3" ]; then echo "$1 already at $3"; return; fi
  rm -rf "$d"; mkdir -p "$d"; git -C "$d" init -q; git -C "$d" remote add origin "$2"
  git -C "$d" fetch -q --depth 1 origin "$3"; git -C "$d" checkout -q FETCH_HEAD
  [ "$(git -C "$d" rev-parse HEAD)" = "$3" ] || { echo "$1: wrong commit"; exit 1; }
  echo "$1 at $3"
}
get opus        https://github.com/xiph/opus.git          ddbe48383984d56acd9e1ab6a090c54ca6b735a6   # tag v1.5.2
get speexdsp    https://github.com/xiph/speexdsp.git      1b28a0f61bc31162979e1f26f3981fc3637095c8   # tag SpeexDSP-1.2.1
get libebur128  https://github.com/jiixyj/libebur128.git  67b33abe1558160ed76ada1322329b0e9e058b02   # tag v1.2.6
get rnnoise     https://github.com/xiph/rnnoise.git       904a876dce1f9ab8860c0a5000ed151f9f6eef58   # tag v0.2
# RNNoise 0.2 keeps its weights outside git: the model named in rnnoise/model_version (0b50c45)
MODEL="rnnoise_data-0b50c45.tar.gz"
MODEL_SHA=4ac81c5c0884ec4bd5907026aaae16209b7b76cd9d7f71af582094a2f98f4b43
if [ ! -f "$U/rnnoise/src/rnnoise_data_little.c" ]; then
  [ "$(cat "$U/rnnoise/model_version")" = "0b50c45" ] || { echo "rnnoise model_version changed"; exit 1; }
  curl -fsSL -o "$U/$MODEL" "https://media.xiph.org/rnnoise/models/$MODEL"
  [ "$(shasum -a 256 "$U/$MODEL" | cut -d' ' -f1)" = "$MODEL_SHA" ] || { echo "$MODEL: wrong checksum"; exit 1; }
  tar -xomf "$U/$MODEL" -C "$U/rnnoise"
fi
echo "fetched"
