#!/bin/bash
# Syncthing, official docker image, GUI on 8384.
source /root/frl-pi/lib.sh
IMG=syncthing/syncthing:latest; N=frl-syncthing
docker rm -f $N >/dev/null 2>&1
say "SYSTEM_USED_MB_BASELINE $(used_mb)"
pull $IMG || exit 1
say "VERSION $(docker image inspect --format '{{index .Config.Labels "org.opencontainers.image.version"}}' $IMG)"
rm -rf /root/containers/frl-syncthing; mkdir -p /root/containers/frl-syncthing
mark_start
docker run -d --name $N -p 8384:8384 -p 22000:22000/tcp -p 22000:22000/udp -v /root/containers/frl-syncthing:/var/syncthing $IMG >/dev/null
wait_http http://127.0.0.1:8384/rest/noauth/health '^200'
measure $N
health_window
docker logs $N 2>&1 | tail -10
docker rm -f $N >/dev/null; rm -rf /root/containers/frl-syncthing; say STOPPED
