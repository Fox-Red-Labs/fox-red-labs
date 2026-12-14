#!/bin/bash
# Build the host replay of a kept MSPM0G3519 key-value dump through upstream FlashDB (third-party/flashdb, unchanged). Run from anywhere; no board needed.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; F="$HERE/../../../third-party/flashdb"; mkdir -p "$HERE/../out/host"
cc -O1 -g -Wno-format -include stddef.h -I"$HERE/replay_cfg" -I"$F/inc" -I"$F/port/fal/inc" -DFDB_KV_CACHE_TABLE_SIZE=${KVC:-512} -DFDB_SECTOR_CACHE_TABLE_SIZE=${SECC:-32} \
  "$HERE/flashdb_replay.c" "$F/src/fdb.c" "$F/src/fdb_kvdb.c" "$F/src/fdb_utils.c" "$F/port/fal/src/fal.c" "$F/port/fal/src/fal_flash.c" "$F/port/fal/src/fal_partition.c" \
  -o "$HERE/../out/host/flashdb_replay"
