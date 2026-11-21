#!/bin/bash
# OctoPrint, official docker image, port 80 in the container mapped to 5000. No printer attached.
source /root/frl-pi/lib.sh
IMG=octoprint/octoprint:latest; N=frl-octoprint
docker rm -f $N >/dev/null 2>&1
say "SYSTEM_USED_MB_BASELINE $(used_mb)"
pull $IMG || exit 1
say "VERSION $(docker image inspect --format '{{index .Config.Labels "org.opencontainers.image.version"}}' $IMG)"
D=/root/containers/frl-octoprint; rm -rf $D; mkdir -p $D/octoprint
# a known API key so the Mac can make an authenticated call without the wizard
printf 'api:\n  key: FRLTESTKEY0123456789ABCDEF012345\n' > $D/octoprint/config.yaml
mark_start
docker run -d --name $N -p 5000:5000 -v $D:/octoprint $IMG >/dev/null
wait_http http://127.0.0.1:5000/ '^[23]'
measure $N
health_window
docker logs $N 2>&1 | tail -12
docker rm -f $N >/dev/null; rm -rf $D; say STOPPED
