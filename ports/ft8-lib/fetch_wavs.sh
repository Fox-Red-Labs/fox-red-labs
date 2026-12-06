#!/bin/bash
# Fetch the four upstream FT8 test recordings the host checks use into third-party/ft8_lib/test/wav/,
# from kgoba/ft8_lib at the pinned commit. The reader copy ships their expected lists (.txt), not the audio.
set -eu
REPO="$(cd "$(dirname "$0")/../.." && pwd)"; SHA=9fec6ca39886edbf96f4f5e71edc76da5074e871
D="$REPO/third-party/ft8_lib/test/wav"
for f in 191111_110130 191111_110615 websdr_test5 20m_busy/test_01; do
  [ -s "$D/$f.wav" ] && continue
  mkdir -p "$(dirname "$D/$f.wav")"
  curl -fsSL "https://raw.githubusercontent.com/kgoba/ft8_lib/$SHA/test/wav/$f.wav" -o "$D/$f.wav"
  echo "fetched $f.wav"
done
