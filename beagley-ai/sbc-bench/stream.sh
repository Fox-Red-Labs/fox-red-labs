#!/bin/bash
# STREAM, built and run in the frl-sbcbench container (host image has no libgomp) (jeffhammond/STREAM 6703f75), 20 M doubles per array (480 MB), gcc -O3 -fopenmp; 1 and 4 threads, 3 runs each.
W=${WORK:-/root/sbc-work}; mkdir -p "$W"; cd "$W" || exit 1
if [ ! -f stream.c ]; then curl -fsSL https://raw.githubusercontent.com/jeffhammond/STREAM/6703f7504a38a8da96b353cadafa64d3c2d7a2d3/stream.c -o stream.c; fi
docker run --rm -v "$W":/w -w /w frl-sbcbench bash -c 'gcc --version | head -1; gcc -O3 -fopenmp -DSTREAM_ARRAY_SIZE=20000000 -DNTIMES=20 stream.c -o stream' || exit 1
for t in 1 4; do for r in 1 2 3; do
  echo "=== threads=$t run=$r"
  docker run --rm -e OMP_NUM_THREADS=$t -v "$W":/w -w /w frl-sbcbench ./stream | grep -E "^(Copy|Scale|Add|Triad|Number of Threads|Array size)|Solution Validates"
done; done
