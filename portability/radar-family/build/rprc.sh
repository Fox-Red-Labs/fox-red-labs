#!/bin/bash
# Runs inside linux/arm64 Debian: out2rprc.exe is a .NET program; mono under amd64 emulation crashes, native arm64 mono works.
set -e
apt-get update -qq >/dev/null && apt-get install -y -qq mono-runtime >/dev/null 2>&1
for out in $(find /work -path '*ti-arm-clang/*.release.out'); do d=$(dirname "$out"); n=$(basename "$out" .out); cd "$d"; mono /sdk/tools/boot/out2rprc/out2rprc.exe "$n.out" "${n}_rprc.bin" >/dev/null; echo "$n $(stat -c %s ${n}_rprc.bin)"; done
