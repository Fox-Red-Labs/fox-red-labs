#!/bin/bash
# Three proof runs on the board, then the Mac reference run. Run from the repo root after ports/sqlite/build.sh.
#   ports/sqlite/host/run3.sh [image]   -> ports/sqlite/logs/proof-run{1,2,3}.txt, ref-run.txt
cd "$(dirname "$0")/../../.." || exit 1
IMG="${1:-ports/sqlite/out-sqlite/sqlite.out}"; PY=${PY:-python3}
for i in 1 2 3; do $PY ports/sqlite/host/sqlite_host.py run "$IMG" ports/sqlite/logs/proof-run$i.txt; done
ports/sqlite/host/build_ref.sh >/dev/null && $PY ports/sqlite/host/sqlite_host.py ref ports/sqlite/logs/ref-run.txt
