#!/bin/bash
# Jellyfin, official docker image, port 8096. No media library, no transcoding.
source /root/frl-pi/lib.sh
IMG=jellyfin/jellyfin:latest; N=frl-jellyfin
docker rm -f $N >/dev/null 2>&1
say "SYSTEM_USED_MB_BASELINE $(used_mb)"
pull $IMG || exit 1
say "VERSION $(docker image inspect --format '{{index .Config.Labels "org.opencontainers.image.version"}}' $IMG)"
D=/root/containers/frl-jellyfin; rm -rf $D; mkdir -p $D/config $D/cache $D/media
mark_start
docker run -d --name $N -p 8096:8096 -v $D/config:/config -v $D/cache:/cache -v $D/media:/media $IMG >/dev/null
wait_http http://127.0.0.1:8096/health '^200'
measure $N
health_window
docker logs $N 2>&1 | tail -10
docker rm -f $N >/dev/null; rm -rf $D; say STOPPED
