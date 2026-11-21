#!/bin/bash
# Compile Lua 5.4.7 (make linux, gcc, default flags), make -j1 and make -j4, 3 runs each, wall seconds.
# (busybox 1.36.1 was tried first: one single-thread build ran past 6 minutes with about half the objects done; stopped to free the shared board.)
W=${WORK:-/root/sbc-work}; mkdir -p "$W"; cd "$W" || exit 1
if [ ! -f lua-5.4.7.tar.gz ]; then curl -fsSL https://www.lua.org/ftp/lua-5.4.7.tar.gz -o lua-5.4.7.tar.gz; fi
echo "9fbf5e28ef86c69858f6d3d34eccc32e911c1a28b4120ff3e84aaa70cfbf1e30  lua-5.4.7.tar.gz" | sha256sum -c - || exit 1
gcc --version | head -1; make --version | head -1
for j in 1 4; do for r in 1 2 3; do
  rm -rf lua && mkdir lua && tar xzf lua-5.4.7.tar.gz -C lua --strip-components=1 || exit 1
  sync; s=$(date +%s.%N)
  ( cd lua && make -j$j linux >make.log 2>&1 ); rc=$?
  e=$(date +%s.%N)
  printf 'compile j=%s run=%s rc=%s wall_s=%.2f objects=%s\n' $j $r $rc "$(echo "$e - $s" | bc)" "$(find lua -name '*.o' | wc -l)"
  [ $rc -ne 0 ] && tail -5 lua/make.log
done; done
rm -rf lua
