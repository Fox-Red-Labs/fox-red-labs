#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Host test of the parser core with the Mac's clang and UBSan (-fsanitize=undefined, includes array bounds).
# AddressSanitizer is not used: even an empty program built with it hangs on the build Mac (checked 2026-12-14). Writes logs/test-run<N>.txt (N = 1..3 with `all`).
set -e
cd "$(dirname "$0")/.."
mkdir -p logs build
python3 tools/make_replay.py --all > /dev/null
clang++ -std=c++11 -O1 -g -Wall -Wextra -fsanitize=undefined -fno-sanitize-recover=undefined tests/test_core.cpp -o build/test_core
if [ "$1" = all ]; then
  for n in 1 2 3; do build/test_core tests/data > logs/test-run$n.txt 2>&1 && echo "run $n ok" || echo "run $n FAILED"; tail -1 logs/test-run$n.txt; done
else
  build/test_core tests/data
fi
