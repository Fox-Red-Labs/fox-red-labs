#!/bin/bash
# Fetch the DLMS/COSEM stack into a scratch folder at a pinned commit. Nothing from it is committed here.
# Gurux GuruxDLMS.c is GPL-2.0 (its LICENSE file is read after the clone). Printing the folder is the only output on success.
set -e
PIN=13f73e975b7b16c29283231cc415b4bceae64793          # 2026-12-04, master
DEST="${1:-${FRL_SCRATCH:-/Volumes/Seagate/frl-scratch}/st-metering}"
mkdir -p "$DEST"; cd "$DEST"
[ -d GuruxDLMS.c/.git ] || git clone -q https://github.com/Gurux/GuruxDLMS.c.git
git -C GuruxDLMS.c fetch -q origin "$PIN" 2>/dev/null || true
git -C GuruxDLMS.c checkout -q "$PIN"
head -3 GuruxDLMS.c/LICENSE | sed -n 1,2p >&2
echo "$DEST/GuruxDLMS.c"
