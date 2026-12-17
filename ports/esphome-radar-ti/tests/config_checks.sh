#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# `esphome config` (validation only: no compile, no board, no network) for the cases the page quotes.
# usage: tests/config_checks.sh <esphome binary> <scratch dir>   writes logs/config-checks.txt
set -u
ES="$1"; W="$2"
cd "$(dirname "$0")/.."
ROOT="$PWD"; TI="$ROOT/../esphome-ti/components"
mkdir -p "$W"
OUT="$ROOT/logs/config-checks.txt"
mask() { sed -e "s#$HOME#<home>#g" -e 's/\x1b\[[0-9;]*m//g'; }
{
echo "# esphome config only (no compile), $($ES version 2>&1 | tail -1), $(date +%Y-%m-%d)"
run() {  # name, yaml file
  echo "== $1"; (cd "$W" && $ES config "$2" > "$2.out" 2>&1; echo "esphome exit $?" >> "$2.out"; tail -${3:-12} "$2.out")
}
HOSTYAML() { cat <<Y
esphome: {name: cfg-test}
host:
logger:
external_components:
  - {source: {type: local, path: $ROOT/components}, components: [ti_mmwave_tracker]}
Y
}
{ HOSTYAML; cat <<Y
uart:
  id: u1
  port: ttyRADAR
  baud_rate: 115200
ti_mmwave_tracker: {id: r1, uart_id: u1}
Y
} > "$W/bad-port.yaml"
run "host: uart port without /dev/" bad-port.yaml
{ HOSTYAML; cat <<Y
uart:
  - {id: u1, port: /dev/ttyRADAR1, baud_rate: 115200}
  - {id: u2, port: /dev/ttyRADAR2, baud_rate: 115200}
ti_mmwave_tracker:
  - {id: r1, uart_id: u1, max_targets: 3}
  - {id: r2, uart_id: u2, max_targets: 4}
Y
} > "$W/two-hubs-differ.yaml"
run "host: two hubs, max_targets 3 and 4" two-hubs-differ.yaml
sed 's/max_targets: 4/max_targets: 3/' "$W/two-hubs-differ.yaml" > "$W/two-hubs-same.yaml"
run "host: two hubs, max_targets 3 and 3" two-hubs-same.yaml 3
for P in cc27xx cc23xx cc35xx; do
  COMP=$P; [ $P = cc23xx ] && COMP=cc27xx,\ cc23xx
  case $P in cc27xx) B=LP_EM_CC2755P10;; cc23xx) B=LP_EM_CC2340R5;; cc35xx) B=LP_EM_CC35X1;; esac
  cat > "$W/$P.yaml" <<Y
esphome: {name: cfg-test}
external_components:
  - {source: {type: local, path: $TI}, components: [$COMP]}
  - {source: {type: local, path: $ROOT/components}, components: [ti_mmwave_tracker]}
$P:
  board: $B
logger:
uart:
  id: u1
  tx_pin: 1
  rx_pin: 2
  baud_rate: 115200
ti_mmwave_tracker: {id: r1, uart_id: u1}
Y
  run "$P: uart block plus the radar component" "$P.yaml" 6
done
} 2>&1 | mask > "$OUT"
cat "$OUT"
