#!/bin/bash
# fetch-qmk.sh <folder>: fetch the QMK source this port was built from into a new folder <folder>/qmk and a Python venv with the qmk tool and hidapi.
# QMK 0.34.8 is commit ec8a1b6549a059cac1d284ec8b6377f63af75d05 (the same short id is in RESULTS-ROWS.csv). Its submodules are pinned by that tag:
#   lib/chibios 6170ddf92d55, lib/chibios-contrib 5a9ad82b6ba4, lib/printf c2e3b4e10d28, lib/lufa 549b97320d51.
# Then: export SCRATCH=<folder>, and run build.sh. Needs git, Python 3 and a network.
set -eu
D="${1:?usage: fetch-qmk.sh <new empty folder>}"
[ -z "$(ls -A "$D" 2>/dev/null)" ] || { echo "$D is not empty" >&2; exit 2; }
mkdir -p "$D"
git clone --depth 1 --branch 0.34.8 https://github.com/qmk/qmk_firmware "$D/qmk"
[ "$(git -C "$D/qmk" rev-parse HEAD)" = ec8a1b6549a059cac1d284ec8b6377f63af75d05 ] || { echo "tag 0.34.8 is not the commit this port was built from" >&2; exit 1; }
git -C "$D/qmk" submodule update --init --depth 1 lib/chibios lib/chibios-contrib lib/printf lib/lufa
python3 -m venv "$D/venv"
"$D/venv/bin/pip" install qmk hidapi
echo "fetched; export SCRATCH=$D"
