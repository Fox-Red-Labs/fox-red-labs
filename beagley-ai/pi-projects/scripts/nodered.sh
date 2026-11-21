#!/bin/bash
# Node-RED, Pi docs method: docker run -p 1880:1880 nodered/node-red
source /root/frl-pi/lib.sh
IMG=nodered/node-red:latest; N=frl-nodered
docker rm -f $N >/dev/null 2>&1; docker rmi $IMG >/dev/null 2>&1
say "SYSTEM_USED_MB_BASELINE $(used_mb)"
pull $IMG || exit 1
say "VERSION $(docker image inspect --format '{{index .Config.Labels "org.label-schema.version"}}' $IMG)"
rm -rf /root/containers/frl-nodered; mkdir -p /root/containers/frl-nodered; chown 1000:1000 /root/containers/frl-nodered
mark_start
# BIND=<board address> publishes the editor on one interface only; Node-RED has no login until adminAuth is set
docker run -d --name $N -p ${BIND:+$BIND:}1880:1880 -v /root/containers/frl-nodered:/data $IMG >/dev/null
wait_http http://127.0.0.1:1880/ '^2'
measure $N
health_window
docker logs $N 2>&1 | tail -15
docker rm -f $N >/dev/null; rm -rf /root/containers/frl-nodered; say STOPPED
