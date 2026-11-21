#!/bin/bash
# guard.sh before|after <label> : log load average and SoC temperatures.
# "before" also waits (up to 15 min) for the 1-minute load average to drop under 0.3.
# The caller holds the shared board lock.
phase=$1; label=$2
snap() {
  echo "[$phase $label] $(date -u +%FT%TZ) load: $(cut -d' ' -f1-3 /proc/loadavg) temps_mC: $(for z in /sys/class/thermal/thermal_zone*/temp; do printf '%s ' "$(cat $z)"; done)"
}
if [ "$phase" = before ]; then
  for i in $(seq 1 90); do
    l=$(cut -d' ' -f1 /proc/loadavg)
    awk -v l="$l" 'BEGIN{exit !(l<0.3)}' && break
    sleep 10
  done
fi
snap
