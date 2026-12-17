#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Clean compile of examples/radar-host.yaml for the ESPHome host platform; writes logs/esphome-host-compile-run<N>.txt.
# usage: tests/host_build.sh <esphome binary> <scratch dir> <N>
set -u
ES="$1"; W="$2"; N="$3"
cd "$(dirname "$0")/.."
ROOT="$PWD"
mkdir -p "$W"
rm -rf "$W/.esphome/build/frl-radar-host"
sed "s#path: ../components#path: $ROOT/components#" examples/radar-host.yaml > "$W/radar-host.yaml"
{
echo "# run $N"
uptime
START=$(date +%s)
(cd "$W" && $ES version && $ES compile radar-host.yaml 2>&1 | sed 's/\x1b\[[0-9;]*m//g'; echo "exit ${PIPESTATUS[0]}")
echo "wall_s $(( $(date +%s) - START ))"
P="$W/.esphome/build/frl-radar-host/.pioenvs/frl-radar-host/program"
echo "program_bytes $(stat -f %z "$P")"
size -m "$P" | head -8
} 2>&1 | sed -e "s#$W#<scratch>#g" -e "s#$HOME#<home>#g" > "logs/esphome-host-compile-run$N.txt"
tail -12 "logs/esphome-host-compile-run$N.txt"
