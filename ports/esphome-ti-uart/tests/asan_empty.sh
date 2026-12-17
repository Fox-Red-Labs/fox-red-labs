#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Why the host tests use UBSan only: a program with an empty main(), built with AddressSanitizer, does not exit on this Mac.
# Builds it, runs it 3 times with a 20 s limit and prints the result of each run.
set -u
W="$(mktemp -d)"
echo 'int main() { return 0; }' > "$W/empty.cpp"
echo "clang: $(clang++ --version | head -1)"
echo "load average at start: $(uptime | sed 's/.*load averages*: //')"
clang++ -fsanitize=address -g "$W/empty.cpp" -o "$W/empty_asan" && echo "built with -fsanitize=address"
for i in 1 2 3; do
  perl -e 'alarm 20; exec @ARGV' "$W/empty_asan"
  rc=$?
  if [ "$rc" = 142 ]; then echo "run $i: still running after 20 s (killed by the alarm, exit 142)"; else echo "run $i: exit $rc"; fi
done
rm -rf "$W"
