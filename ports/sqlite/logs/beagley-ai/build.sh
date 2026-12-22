#!/bin/sh
# on the board: sh build.sh O2|O3   (same flags as ports/sqlite/host/build_ref.sh; output out-ref/ref-O2 or ref-O3)
cd /root/sqlite-port || exit 1; SQ=/root/sqlite-port/sqlite; mkdir -p out-ref
OPT=-$1
date +%s > /tmp/build-$1.start
gcc $OPT -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_OMIT_WAL -DSQLITE_OMIT_SHARED_CACHE -DSQLITE_OMIT_LOCALTIME -DSQLITE_OMIT_DEPRECATED -DSQLITE_TEMP_STORE=3 -DSQLITE_MAX_MMAP_SIZE=0 -DSQLITE_DQS=0 -I$SQ -Ishell host/ref_main.c shell/sqlshell.c $SQ/sqlite3.c -o out-ref/ref-$1 -lm
echo "rc=$? build seconds $(( $(date +%s) - $(cat /tmp/build-$1.start) ))"
