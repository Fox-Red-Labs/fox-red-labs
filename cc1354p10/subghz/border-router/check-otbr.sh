#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, rupolom
#
# Checks the S1G border router: which channels it takes, that it forms a network, and, if
# asked, that a second device joins through it and answers pings.
#
#   check-otbr.sh                              on a simulated radio, no kit needed
#   check-otbr.sh --radio <serial device>      on a kit running the driver folder's ot-rcp
#
#   --joiner <code>  also let one device join with this joiner code and ping it. On a second
#                    kit running the driver folder's ot-cli-ftd, once "waiting" is printed:
#                    factoryreset, ifconfig up, joiner start <code>, then thread start
#   --cca <dBm>      clear-channel threshold of the radio (the driver's default is -80)
#   --channel <n>    channel of the network (default 12)
#
# No root: it runs in private user, network and mount namespaces, so the computer's own
# network, /run and /var/lib are not touched, and the network it forms is gone when it ends.
# Prints one PASS or FAIL line per check; exits 1 on a FAIL. Network keys are not printed.
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${OTBR_OUT:-$HERE/out}
RADIO="" PSKD="" CCA="" CHANNEL=12 W=""
usage() { sed -n '8,16p' "$0" | cut -c3- >&2; exit 2; }
ALL=("$@")
while [ $# -gt 0 ]; do
  [ $# -ge 2 ] || usage
  case $1 in
    --radio) RADIO=$2 ;; --joiner) PSKD=$2 ;; --cca) CCA=$2 ;; --channel) CHANNEL=$2 ;; --inner) W=$2 ;; *) usage ;;
  esac
  shift 2
done
[[ $CHANNEL =~ ^[0-9]+$ ]] || usage
[ -z "$CCA" ] || [[ $CCA =~ ^-[0-9]+$ ]] || usage
if [ -z "$W" ]; then
  for f in otbr-agent ot-ctl ot-rcp-sim; do
    [ -x "$OUT/$f" ] || { echo "no $OUT/$f; run build-otbr.sh first" >&2; exit 2; }
  done
  [ -z "$RADIO" ] || [ -c "$RADIO" ] || { echo "$RADIO is not a serial device" >&2; exit 2; }
  W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
  unshare -r -n -m bash "$0" --inner "$W" "${ALL[@]}"
  exit $?
fi

FAIL=0
mount -t tmpfs tmpfs /run && mount -t tmpfs tmpfs /var/lib || exit 2
mkdir -p /var/lib/thread
ip link set lo up
ip link add infra0 type dummy && ip link set infra0 multicast on up
cd "$W"   # the simulated radio keeps its settings in ./tmp
URL="spinel+hdlc+forkpty://$OUT/ot-rcp-sim?forkpty-arg=2"
[ -z "$RADIO" ] || URL="spinel+hdlc+uart://$RADIO?uart-baudrate=921600"
"$OUT/otbr-agent" -I wpan0 -B infra0 -d 6 "$URL" > agent.log 2>&1 &
AG=$!; trap 'kill $AG 2>/dev/null; wait 2>/dev/null' EXIT
C() { "$OUT/ot-ctl" -I wpan0 "$@" 2>&1 | tr -d '\r'; }
check() { if [ "$2" = "$3" ]; then echo "PASS  $1: $2"; else echo "FAIL  $1: got '$2', expected '$3'"; FAIL=1; fi; }
takes() { C channel "$1" | tail -1 | grep -q '^Done' && echo yes || echo no; }
wait_for() { # <seconds> <expected first line> <ot-ctl words...>; prints the last first line
  local n=$1 want=$2 got=""; shift 2
  for _ in $(seq 1 "$n"); do got=$(C "$@" | head -1); [ "$got" = "$want" ] && break; sleep 1; done
  echo "$got"
}

[ "$(wait_for 30 disabled state)" = disabled ] || { echo "FAIL  the border router did not start"; grep -iE 'fail|error' agent.log | head -3; exit 1; }
echo "      radio: $(C rcp version | head -1)"
check "channels the radio reports" "$(C channel supported | head -1)" 0x1f8d8df
for ch in 0 3 12 24; do check "takes channel $ch" "$(takes $ch)" yes; done
for ch in 13 25 26; do check "takes channel $ch" "$(takes $ch)" no; done
[ -z "$CCA" ] || C ccathreshold "$CCA" > /dev/null
C dataset init new > /dev/null; C dataset channel "$CHANNEL" > /dev/null; C dataset commit active > /dev/null
C ifconfig up > /dev/null; C thread start > /dev/null
T=$SECONDS
check "forms a network" "$(wait_for 60 leader state)" leader
echo "      after $((SECONDS - T)) s"
check "channel in use" "$(C channel | head -1)" "$CHANNEL"
# Starts by itself once border routing has settled on the dummy interface.
check "SRP server (Matter devices register here)" "$(wait_for 90 running srp server state)" running

if [ -n "$PSKD" ]; then
  C commissioner start > /dev/null
  check "commissioner" "$(wait_for 30 active commissioner state)" active
  C commissioner joiner add '*' "$PSKD" 300 | grep -q Done || { echo "FAIL  joiner code refused"; exit 1; }
  echo "      waiting up to 300 s for a device to join"
  T=$SECONDS CHILD=""
  # First child, else first neighbouring router: a joined full device may take that role soon.
  for _ in $(seq 1 300); do
    CHILD=$(C neighbor table | grep -oE '0x[0-9a-f]{4}' | head -1); [ -n "$CHILD" ] && break; sleep 1
  done
  [ -n "$CHILD" ] || { echo "FAIL  no device joined"; exit 1; }
  echo "PASS  a device joined after $((SECONDS - T)) s"
  # Ping the device's mesh-local address. Its role address (RLOC16) changes when it turns from
  # child to router, which a joined full device does at a random moment in its first minutes.
  # The device answers a ping to all nodes from its mesh-local address, so that finds it.
  PREFIX=$(C dataset active | sed -n 's#^Mesh Local Prefix: \(.*\)::/64$#\1#p')
  PEER=""
  for _ in $(seq 1 20); do
    PEER=$(C ping ff03::1 16 1 1 64 2 | sed -n "s/.* bytes from \($PREFIX:[0-9a-f:]*\): icmp_seq.*/\1/p" | grep -v ':0:ff:fe00:' | head -1)
    [ -n "$PEER" ] && break; sleep 1
  done
  [ -n "$PEER" ] || { echo "FAIL  the device answered no ping to all nodes"; exit 1; }
  role() { C neighbor table | grep -m1 -oE '\| +[CR] +\| 0x[0-9a-f]{4}'; }
  pings() { # <size>; sets GOT and RTT
    local r; r=$(C ping "$PEER" "$1" 20 1 | grep 'packets transmitted')
    GOT=$(sed -n 's/.*, \([0-9]*\) packets received.*/\1/p' <<< "$r")
    RTT=$(sed -n 's#.*= \([0-9.]*/[0-9.]*/[0-9.]*\) ms.*#\1#p' <<< "$r")
  }
  for size in 64 500 1000; do
    BEFORE=$(role); pings $size
    if [ "$GOT" != 20 ] && [ "$(role)" != "$BEFORE" ]; then
      # The border router sends to the old role address until it has looked up the new one.
      echo "      ping, $size bytes: $GOT of 20 while the device changed role; once more:"
      pings $size
    fi
    check "ping, $size bytes, replies of 20" "$GOT" 20
    echo "      round trip min/avg/max $RTT ms"
  done
  case $(role) in *R*) echo "      the device is now a router" ;; *) echo "      the device is still a child" ;; esac
fi
exit $FAIL
