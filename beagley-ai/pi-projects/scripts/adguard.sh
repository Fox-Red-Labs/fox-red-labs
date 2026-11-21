#!/bin/bash
# AdGuard Home, official docker image: setup wizard on 3000, DNS on port 53 of the board's own address only.
source /root/frl-pi/lib.sh
IMG=adguard/adguardhome:latest; N=frl-adguard
docker rm -f $N >/dev/null 2>&1
say "SYSTEM_USED_MB_BASELINE $(used_mb)"
pull $IMG || exit 1
say "VERSION $(docker image inspect --format '{{index .Config.Labels "org.opencontainers.image.version"}}' $IMG)"
rm -rf /root/containers/frl-adguard; mkdir -p /root/containers/frl-adguard/work /root/containers/frl-adguard/conf
mark_start
docker run -d --name $N -p $BOARD_IP:53:53/tcp -p $BOARD_IP:53:53/udp -p 3000:3000/tcp -p 8081:80/tcp \
  -v /root/containers/frl-adguard/work:/opt/adguardhome/work -v /root/containers/frl-adguard/conf:/opt/adguardhome/conf $IMG >/dev/null
wait_http http://127.0.0.1:3000/ '^[23]'
# first-run setup through the install API (same call the wizard makes); web moves to port 80 in the container
curl -s -m 20 -X POST -H 'Content-Type: application/json' -d '{"web":{"ip":"0.0.0.0","port":80},"dns":{"ip":"0.0.0.0","port":53},"username":"frl","password":"frl-test-pass-1"}' http://127.0.0.1:3000/control/install/configure -w "SETUP http=%{http_code}\n"
wait_http http://127.0.0.1:8081/login.html '^200' 120
say "READY_AFTER_SETUP_SECS $(el $T0 $(ts))"
measure $N
health_window
docker logs $N 2>&1 | tail -10
docker rm -f $N >/dev/null; rm -rf /root/containers/frl-adguard; say STOPPED
