#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Runs `esphome config` on bad uart: YAMLs and prints each refusal. Each YAML is frl-uart-plain.yaml (CC2755P10) or
# frl-uart-cc23xx.yaml (CC2340R5) with the one change named in the case. Host only; no board.
# Usage, from a folder made by make_workdir.sh:  ESPHOME=<venv>/bin/esphome  bash <this file>  > logs/config-refusals.txt
set -u
ESPHOME="${ESPHOME:?set ESPHOME to the esphome executable of the 2026.9.1 venv}"
mkdir -p neg
case_() {  # name, base yaml, sed script
  sed "$3" "$2" > "neg/$1.yaml"
  sed -i.bak 's|path: components|path: ../components|' "neg/$1.yaml"; rm -f "neg/$1.yaml.bak"
  echo "=== $1  ($2 with: $3)"
  "$ESPHOME" config "neg/$1.yaml" 2>&1 | grep -v "^WARNING Spaces in" | cut_dump "$1"
}
cut_dump() {  # drop ESPHome's echo of the config after the message (the SWD message comes after it, so that case keeps all)
  if [ "$1" = swd-pin ]; then cat; else awk '/^  - id:/ {exit} {print}'; fi
}
echo "# esphome config on YAMLs the UART backend must refuse (host only). Each case is a base YAML with the one change named."
P=frl-uart-plain.yaml
C=frl-uart-cc23xx.yaml
case_ fast-baud       $P 's|baud_rate: 115200|baud_rate: 3000000|'
case_ logger-uart0    $P 's|tx_pin: DIO21|tx_pin: DIO1|; s|rx_pin: DIO22|rx_pin: DIO2|'
case_ mixed-uarts     $P 's|rx_pin: DIO22|rx_pin: DIO2|'
case_ not-uart-pin    $P 's|tx_pin: DIO21|tx_pin: DIO11|'
case_ small-ring      $P 's|rx_buffer_size: 256|rx_buffer_size: 8|'
case_ swd-pin         $P 's|tx_pin: DIO21|tx_pin: DIO9|'
case_ spi-flash-pins  $P 's|tx_pin: DIO21|tx_pin: DIO3|; s|rx_pin: DIO22|rx_pin: DIO4|'
# the CC2340R5 has one UART and the logger owns it: logger: listed after cc23xx:, then the same uart: block
awk '/^uart:/{print "logger:\n  level: INFO\n"} {print}' "$C" | sed 's|path: components|path: ../components|' > neg/cc2340r5-logger.yaml
echo "=== cc2340r5-logger  ($C with: a logger: block added before uart:)"
"$ESPHOME" config neg/cc2340r5-logger.yaml 2>&1 | grep -v "^WARNING Spaces in" | cut_dump x
