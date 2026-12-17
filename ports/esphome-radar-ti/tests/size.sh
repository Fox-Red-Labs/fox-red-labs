#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Object size of the parser core for the build Mac's own CPU (not a Cortex-M4F): writes logs/core-object-size-host.txt.
cd "$(dirname "$0")/.."
mkdir -p build logs
{
  echo "# $(date +%Y-%m-%d) host object size of tracker_core.h; the Mac's arm64 CPU, not a TI core"
  echo '$ clang++ -std=c++11 -Os -c tests/size_probe.cpp -o build/size_probe.o'
  clang++ -std=c++11 -Os -c tests/size_probe.cpp -o build/size_probe.o
  echo '$ size -m build/size_probe.o'
  size -m build/size_probe.o
  clang++ --version | head -1
} > logs/core-object-size-host.txt 2>&1
cat logs/core-object-size-host.txt
