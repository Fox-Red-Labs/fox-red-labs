#!/bin/bash
# Fetch Fusion 1.3.4 (xioTechnologies/Fusion, MIT) at its pinned commit into out-work/fusion, a folder git ignores.
# Nothing is fetched when third-party/fusion exists. SPDX-License-Identifier: BSD-3-Clause
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
PIN=1c688c3e924e22b3173c4475b334a9f2cf48f551
[ -d "$REPO/third-party/fusion/Fusion" ] && { echo "third-party/fusion is present; nothing to fetch"; exit 0; }
D="$HERE/out-work/fusion"
if [ ! -d "$D/.git" ]; then
  mkdir -p "$HERE/out-work"
  git clone --quiet --depth 1 --branch v1.3.4 https://github.com/xioTechnologies/Fusion.git "$D"
fi
HEAD="$(git -C "$D" rev-parse HEAD)"
[ "$HEAD" = "$PIN" ] || { echo "fetch.sh: $D is at $HEAD, expected $PIN"; exit 1; }
echo "Fusion 1.3.4 at $PIN in out-work/fusion"
