#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Rebuild the two target files from TI's CMSIS device family packs. Host only: no probe, no board.
# Needs: cargo (rustup, default per-user install), `cargo install target-gen --locked`, python3.
# Usage: build.sh <work dir>   (packs are downloaded and unpacked there; nothing from the packs is written into the repo)
set -euo pipefail
W=${1:?work dir}
HERE=$(cd "$(dirname "$0")" && pwd)
BASE=https://software-dl.ti.com/msp430/esd/MSPM0-CMSIS
mkdir -p "$W/mspm33" "$W/am13" "$W/gen"
curl -fsSL -o "$W/mspm33.pack" "$BASE/MSPM33C321A/latest/exports/TexasInstruments.MSPM33C321A_DFP.1.0.0.pack"
curl -fsSL -o "$W/am13.pack" "$BASE/AM13E230X/latest/exports/TexasInstruments.AM13E230X_DFP.1.0.0.pack"
(cd "$W/mspm33" && unzip -qo ../mspm33.pack)
(cd "$W/am13" && unzip -qo ../am13.pack)
target-gen pack "$W/mspm33" "$W/gen/mspm33"
target-gen pack "$W/am13" "$W/gen/am13"
python3 -I "$HERE/tools/make_targets.py" "$W/gen/mspm33/MSPM33C321A_Series.yaml" "$W/gen/am13/AM13E230X_Series.yaml" "$HERE/targets"
python3 -I "$HERE/tools/check_targets.py" "$HERE/targets"
(cd "$HERE/tools/yamlcheck" && cargo build --release -q)
"$HERE/tools/yamlcheck/target/release/yamlcheck" "$HERE/targets/MSPM33C321A_Series.yaml" MSPM33C321A
"$HERE/tools/yamlcheck/target/release/yamlcheck" "$HERE/targets/AM13E230X_Series.yaml" AM13E23019
