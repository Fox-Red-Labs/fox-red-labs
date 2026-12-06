#!/bin/bash
# Build the Mac reference runner: SQLite 3.54.1 with the board's compile options, -O2, same prompt code. Output: ports/sqlite/out-ref/ref
set -e
H="$(cd "$(dirname "$0")/.." && pwd)"; SQ="$H/../../third-party/sqlite"; mkdir -p "$H/out-ref"
cc -O2 -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_OMIT_WAL -DSQLITE_OMIT_SHARED_CACHE -DSQLITE_OMIT_LOCALTIME -DSQLITE_OMIT_DEPRECATED \
  -DSQLITE_TEMP_STORE=3 -DSQLITE_MAX_MMAP_SIZE=0 -DSQLITE_DQS=0 -I"$SQ" -I"$H/shell" "$H/host/ref_main.c" "$H/shell/sqlshell.c" "$SQ/sqlite3.c" -o "$H/out-ref/ref" -lm
echo "built $H/out-ref/ref"
