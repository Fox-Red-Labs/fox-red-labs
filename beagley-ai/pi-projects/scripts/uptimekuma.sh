#!/bin/bash
# Uptime Kuma, project README method: docker run -p 3001:3001 -v data louislam/uptime-kuma
source /root/frl-pi/lib.sh
IMG=${IMG:-louislam/uptime-kuma:2}; N=frl-kuma
docker rm -f $N >/dev/null 2>&1
say "SYSTEM_USED_MB_BASELINE $(used_mb)"
pull $IMG || exit 1
say "VERSION $(docker image inspect --format '{{index .Config.Labels "org.opencontainers.image.version"}}' $IMG)"
rm -rf /root/containers/frl-kuma; mkdir -p /root/containers/frl-kuma
mark_start
docker run -d --name $N -p 3001:3001 -v /root/containers/frl-kuma:/app/data $IMG >/dev/null
wait_http http://127.0.0.1:3001/ '^[23]'
# v2 first asks which database to use; the wizard's "SQLite" choice is this POST (a change versus the v1 instructions)
say "ENTRY_PAGE_FIRST $(curl -s -m 5 http://127.0.0.1:3001/api/entry-page)"
say "DB_SETUP $(curl -s -m 60 -X POST -H 'Content-Type: application/json' -d '{"dbConfig":{"type":"sqlite"}}' http://127.0.0.1:3001/setup-database)"
for i in $(seq 1 90); do sleep 2; E=$(curl -s -m 5 http://127.0.0.1:3001/api/entry-page); echo "$E" | grep -q setup-database || break; done
say "ENTRY_PAGE_AFTER $E at $(el $T0 $(ts)) s from docker run"
measure $N
health_window
docker logs $N 2>&1 | tail -15
docker rm -f $N >/dev/null; rm -rf /root/containers/frl-kuma; say STOPPED
