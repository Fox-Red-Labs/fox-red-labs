#!/bin/bash
# 7-zip 16.02 (p7zip 16.02 source from Debian's pool), the version the Raspberry Pi results in sbc-bench's list were made with.
# The bookworm container ships 7-Zip 26.02 under the package name "16.02+really26.02", so build 16.02 here and run its
# built-in benchmark: 3 times on 4 threads, then once pinned to cpu0 on 1 thread (the way sbc-bench does it).
W=${WORK:-/root/sbc-work}; mkdir -p "$W"; cd "$W" || exit 1
if [ ! -f p7zip_16.02+dfsg.orig.tar.xz ]; then curl -fsSL http://deb.debian.org/debian/pool/main/p/p7zip/p7zip_16.02+dfsg.orig.tar.xz -o p7zip_16.02+dfsg.orig.tar.xz; fi
sha256sum p7zip_16.02+dfsg.orig.tar.xz
docker run --rm -v "$W":/w -w /w frl-sbcbench bash -c '
  set -e
  rm -rf p7z16 && mkdir p7z16 && tar xJf p7zip_16.02+dfsg.orig.tar.xz -C p7z16 --strip-components=1
  cd p7z16 && cp makefile.linux_any_cpu_gcc_4.X makefile.machine
  make -j4 7za OPTFLAGS="-O2 -std=gnu++03 -fpermissive" >build.log 2>&1 || { tail -20 build.log; exit 1; }
  ls -l bin/7za
  echo "--- 4 threads x3"
  for i in 1 2 3; do ./bin/7za b -mmt=4 | grep -E "^(Avr|Tot)"; done
  echo "--- 1 thread, cpu0"
  taskset -c 0 ./bin/7za b -mmt=1 | grep -E "^(Avr|Tot)"
'
