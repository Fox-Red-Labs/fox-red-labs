#!/bin/bash
# sbc-bench 0.9.72 (commit 21eac6f), mode -c, unattended, in a Debian container.
# Result log lands in $OUT/sbc-bench-full.log
HERE=$(cd "$(dirname "$0")" && pwd); OUT=${OUT:-$HERE/logs}; mkdir -p "$OUT"
# The script is third-party/sbc-bench/sbc-bench.sh; copy it next to this file when the folder is on the board.
SB=$HERE/sbc-bench.sh; [ -f "$SB" ] || SB=$HERE/../../third-party/sbc-bench/sbc-bench.sh
docker image inspect frl-sbcbench >/dev/null 2>&1 || docker build -q -t frl-sbcbench "$HERE"
docker run --rm --privileged --pid=host --net=host -e MODE=unattended \
  -v "$SB":/sbc-bench.sh:ro -v "$OUT":/out \
  frl-sbcbench bash -c '/bin/bash /sbc-bench.sh -c; cp /var/log/sbc-bench.log /out/sbc-bench-full.log 2>/dev/null'
