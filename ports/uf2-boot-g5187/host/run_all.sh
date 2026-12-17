#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# The whole proof, three runs of each: run_all.sh <backchannel port> <probe serial>. Needs the drive up (the board in the bootloader).
# Logs: logs/proof-small-run.txt (6-block files), logs/proof-big-run.txt (100 kB images), logs/refuse-*.txt (files that must be refused).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; cd "$HERE/.." || exit 2; PORT="$1"; PROBE="$2"
python3 host/uf2_proof.py run "$PORT" logs/proof-small --runs 3 --probe "$PROBE"
python3 host/uf2_proof.py run "$PORT" logs/proof-big --runs 3 --probe "$PROBE" --big
