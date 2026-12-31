#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, rupolom
#
# Matter over S1G Thread from end to end. Starts the border router on a CC1354P10 radio
# co-processor, forms a new Thread network, lets the light join with its joiner code, pairs
# it with chip-tool over that network, then switches it on and off and reads it back.
#
#   pair-light.sh --radio <serial device> --joiner <code> --passcode <number> [options]
#
#   --radio     the kit running the driver folder's ot-rcp, e.g. /dev/ttyACM0 (921600 baud)
#   --joiner    the joiner code the light was built with
#   --passcode  the light's Matter setup passcode; the light prints it at start
#   --channel <n>   Thread channel, 0 to 24 less the ones the driver leaves out (default 12)
#   --cca <dBm>     clear-channel threshold of the co-processor (the driver's default is -80)
#   --cycles <n>    on, read, off, read, this many times (default 5)
#   --timeout <s>   longest wait for the join and for the pairing, each (default 300)
#
# Start it with the light powered but on no network yet (light-<n>-blank-settings.hex). No
# root: it runs in private user, network and mount namespaces, so the Thread network and the
# controller exist only while it runs and the computer's own network is not touched.
# Prints one line per step and exits 1 at the first failure. Logs go to a new folder, mode
# 700, named at the end; they hold the network's keys, so delete them when done.
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
BR=${OTBR_OUT:-$HERE/../border-router/out}
CT=${CHIP_TOOL:-$HERE/out/chip-tool}
RADIO="" PSKD="" PASSCODE="" CCA="" CHANNEL=12 CYCLES=5 LIMIT=300 W=""
usage() { sed -n '9,17p' "$0" | cut -c3- >&2; exit 2; }
ALL=("$@")
while [ $# -gt 0 ]; do
  [ $# -ge 2 ] || usage
  case $1 in
    --radio) RADIO=$2 ;; --joiner) PSKD=$2 ;; --passcode) PASSCODE=$2 ;; --cca) CCA=$2 ;;
    --channel) CHANNEL=$2 ;; --cycles) CYCLES=$2 ;; --timeout) LIMIT=$2 ;; --inner) W=$2 ;; *) usage ;;
  esac
  shift 2
done
[ -n "$RADIO" ] && [ -n "$PSKD" ] && [ -n "$PASSCODE" ] || usage
[[ $CYCLES =~ ^[0-9]+$ && $LIMIT =~ ^[0-9]+$ && $PASSCODE =~ ^[0-9]+$ && $CHANNEL =~ ^[0-9]+$ ]] || usage
[ -z "$CCA" ] || [[ $CCA =~ ^-[0-9]+$ ]] || usage
if [ -z "$W" ]; then
  for f in "$BR/otbr-agent" "$BR/ot-ctl" "$CT"; do [ -x "$f" ] || { echo "missing $f" >&2; exit 2; }; done
  [ -c "$RADIO" ] || { echo "$RADIO is not a serial device" >&2; exit 2; }
  W=$(mktemp -d "${TMPDIR:-/tmp}/pair-light.XXXXXX")
  unshare -r -n -m bash "$0" --inner "$W" "${ALL[@]}"; RC=$?
  echo "logs: $W"
  exit $RC
fi

T0=$(date +%s)
say() { printf '%4d s  %s\n' $(( $(date +%s) - T0 )) "$*"; }
die() { say "FAIL  $*"; exit 1; }
C() { "$BR/ot-ctl" -I wpan0 "$@" 2>&1 | tr -d '\r'; }
until_is() { # <seconds> <expected first line> <ot-ctl words...>
  local n=$1 want=$2; shift 2
  for _ in $(seq 1 "$n"); do [ "$(C "$@" | head -1)" = "$want" ] && return 0; sleep 1; done
  return 1
}

mount -t tmpfs tmpfs /run && mount -t tmpfs tmpfs /var/lib || exit 2
mkdir -p /var/lib/thread "$W/controller"
ip link set lo up
ip link add infra0 type dummy && ip link set infra0 multicast on up
cd "$W"
"$BR/otbr-agent" -I wpan0 -B infra0 -d 6 "spinel+hdlc+uart://$RADIO?uart-baudrate=921600" > otbr-agent.log 2>&1 &
AGENT=$!
trap 'kill $AGENT 2>/dev/null; wait 2>/dev/null' EXIT
until_is 30 disabled state || die "the border router did not start (is the ot-rcp on $RADIO?)"
say "border router up; channels $(C channel supported | head -1)"
[ -z "$CCA" ] || C ccathreshold "$CCA" | grep -q Done || die "clear-channel threshold refused"

# A new network every run. Its keys are never printed.
C dataset init new | grep -q Done && C dataset channel "$CHANNEL" | grep -q Done && C dataset commit active | grep -q Done \
  || die "no new network on channel $CHANNEL"
C ifconfig up > /dev/null; C thread start > /dev/null
until_is 60 leader state || die "no network formed; state $(C state | head -1)"
say "leader of a new network on channel $(C channel | head -1)"
C commissioner start > /dev/null
until_is 30 active commissioner state || die "the commissioner did not start"
C commissioner joiner add '*' "$PSKD" "$((LIMIT + 60))" | grep -q Done || die "joiner code refused"
say "waiting for the light to join"

ADDR=""
for _ in $(seq 1 "$LIMIT"); do
  ADDR=$(C srp server service | awk '/_matterc._udp/{m=1} m && /addresses:/{gsub(/[][,]/,""); print $2; exit}')
  [ -n "$ADDR" ] && break; sleep 1
done
[ -n "$ADDR" ] || die "the light did not join and register within $LIMIT s"
say "light joined and registered with the border router"
ping -6 -c 5 -i 0.5 -W 3 "$ADDR" > ping.log 2>&1
say "ping: $(grep -oE '[0-9]+ received' ping.log || echo 'no reply'), $(grep -oE '= [0-9./]+ ms' ping.log | cut -d/ -f2 || true) ms average"

ct() { timeout "$LIMIT" "$CT" "$@" --storage-directory "$W/controller" >> chip-tool.log 2>&1; }
now() { date +%s%N; }
t=$(now); ct pairing already-discovered 1 "$PASSCODE" "$ADDR" 5540 || die "pairing failed (chip-tool.log)"
t=$(( ($(now) - t) / 100000000 )); say "paired in $((t / 10)).$((t % 10)) s"

is_on() { # reads the light; prints TRUE or FALSE
  timeout "$LIMIT" "$CT" onoff read on-off 1 1 --storage-directory "$W/controller" > read.log 2>&1
  cat read.log >> chip-tool.log; grep -oE 'OnOff: (TRUE|FALSE)' read.log | tail -1 | cut -d' ' -f2
}
GOOD=0 SUM=0
for i in $(seq 1 "$CYCLES"); do
  for want in on:TRUE off:FALSE; do
    t=$(now)
    if ct onoff "${want%:*}" 1 1 && [ "$(is_on)" = "${want#*:}" ]; then GOOD=$((GOOD + 1)); else say "cycle $i: ${want%:*} FAILED"; fi
    SUM=$((SUM + ($(now) - t) / 1000000))
  done
done
[ "$CYCLES" -gt 0 ] && say "switched and read back: $GOOD of $((CYCLES * 2)), $((SUM / (CYCLES * 2))) ms each on average (two new secure sessions each)"
timeout "$LIMIT" "$CT" threadnetworkdiagnostics read channel 1 0 --storage-directory "$W/controller" 2>&1 | tee -a chip-tool.log | grep -oE 'Channel: [0-9]+' | tail -1 | sed 's/^/        the light reports /'
[ "$GOOD" = $((CYCLES * 2)) ] || die "not every command was confirmed"
say "PASS"
