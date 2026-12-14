#!/bin/bash
# Build and run the host proof of the portable self-test code three times. Logs: logs/host-run{1,2,3}.log
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; cd "$HERE"; mkdir -p out logs
cc -std=gnu99 -O1 -Wall -Wno-unused-function -Isrc host/test_stl_host.c src/stl_ram.c src/stl_crc.c src/stl_clock.c src/stl_wdg.c src/stl_stack.c src/stl_flow.c src/stl_cpu.c -o out/test_stl_host
python3 host/crc_ref.py > logs/crc-reference.txt
for i in 1 2 3; do ./out/test_stl_host > logs/host-run$i.log; tail -1 logs/host-run$i.log; done
