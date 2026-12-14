#!/bin/bash
# Build the host cut simulation (no board): bash build_cutsim.sh [GRAN bits, default 64]; output out/host/flashdb_cutsim-g<GRAN>
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; F="$HERE/../../../third-party/flashdb"; G="${1:-64}"; mkdir -p "$HERE/../out/host"
cc -O2 -Wno-format -include stddef.h -DFDB_WRITE_GRAN=$G -I"$HERE/replay_cfg" -I"$F/inc" -I"$F/port/fal/inc" -DFDB_KV_CACHE_TABLE_SIZE=${KVC:-512} -DFDB_SECTOR_CACHE_TABLE_SIZE=${SECC:-32} \
  "$HERE/flashdb_cutsim.c" "$F/src/fdb.c" "$F/src/fdb_kvdb.c" "$F/src/fdb_utils.c" "$F/port/fal/src/fal.c" "$F/port/fal/src/fal_flash.c" "$F/port/fal/src/fal_partition.c" \
  -o "$HERE/../out/host/flashdb_cutsim-g$G${SUFFIX:-}"
