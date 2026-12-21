#!/bin/bash
# Fetch ascon/ascon-c (CC0-1.0) at its pinned commit into out-work/ascon-c, a folder git ignores. SPDX-License-Identifier: BSD-3-Clause
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; PIN=446347f21b209f3921c65ece70027c366cbe1693; D="$HERE/out-work/ascon-c"
if [ ! -d "$D/.git" ]; then
  mkdir -p "$D"; git -C "$D" init -q; git -C "$D" fetch -q --depth 1 https://github.com/ascon/ascon-c "$PIN"; git -C "$D" -c advice.detachedHead=false checkout -q FETCH_HEAD
fi
[ "$(git -C "$D" rev-parse HEAD)" = "$PIN" ] || { echo "fetch.sh: $D is not at $PIN"; exit 1; }
echo "ascon-c at $PIN in out-work/ascon-c"
