#!/bin/bash
# WireGuard. Part A: wg-easy as its docs say (kernel WireGuard). Part B (the fix): same image plus wireguard-go,
# a userspace implementation, because the board's kernel has no CONFIG_WIREGUARD. Tunnel test: a client container
# on the same board talks to the server through the board's own address. No router or host network change.
source /root/frl-pi/lib.sh
IMG=ghcr.io/wg-easy/wg-easy:15; N=frl-wg; C=frl-wgclient
docker rm -f $N $C >/dev/null 2>&1
say "SYSTEM_USED_MB_BASELINE $(used_mb)"
say "KERNEL $(uname -r) wireguard_config=$(zcat /proc/config.gz | grep WIREGUARD) tun=$(ls /dev/net/tun)"
pull $IMG || exit 1
say "VERSION $(docker image inspect --format '{{index .Config.Labels "org.opencontainers.image.version"}}' $IMG)"
D=/root/containers/frl-wg; rm -rf $D; mkdir -p $D
RUN="docker run -d --name $N --cap-add NET_ADMIN --cap-add SYS_MODULE --sysctl net.ipv4.conf.all.src_valid_mark=1 --sysctl net.ipv4.ip_forward=1 -p 51820:51820/udp -p 51821:51821/tcp -v $D:/etc/wireguard -e INSECURE=true -e INIT_ENABLED=true -e INIT_USERNAME=frl -e INIT_PASSWORD=Frl-test-pass-1 -e INIT_HOST=$BOARD_IP -e INIT_PORT=51820"
say "=== PART A: stock wg-easy"
mark_start
$RUN $IMG >/dev/null
wait_http http://127.0.0.1:51821/ '^[23]' 120
sleep 20
say "A_CONTAINER_STATE $(docker inspect --format '{{.State.Status}} restarting={{.State.Restarting}} exit={{.State.ExitCode}}' $N)"
docker logs $N 2>&1 | tail -25
say "A_WG0 $(docker exec $N ip link show wg0 2>&1 | head -2)"
docker rm -f $N >/dev/null; rm -rf $D; mkdir -p $D
say "=== PART B: same image, userspace WireGuard (wireguard-go is already in the image)"
mark_start
docker run -d --name $N --cap-add NET_ADMIN --device /dev/net/tun --sysctl net.ipv4.conf.all.src_valid_mark=1 --sysctl net.ipv4.ip_forward=1 -e DISABLE_IPV6=true -p 51820:51820/udp -p 51821:51821/tcp -v $D:/etc/wireguard -e INSECURE=true -e INIT_ENABLED=true -e INIT_USERNAME=frl -e INIT_PASSWORD=Frl-test-pass-1 -e INIT_HOST=$BOARD_IP -e INIT_PORT=51820 -e WG_QUICK_USERSPACE_IMPLEMENTATION=wireguard-go -e WG_I_PREFER_BUGGY_USERSPACE_TO_POLISHED_KERNEL_MODULE=1 $IMG >/dev/null
wait_http http://127.0.0.1:51821/ '^[23]' 120
sleep 15
say "B_CONTAINER_STATE $(docker inspect --format '{{.State.Status}} restarting={{.State.Restarting}}' $N)"
docker logs $N 2>&1 | tail -15
say "B_WG0 $(docker exec $N wg show 2>&1 | head -4)"
measure $N
health_window
docker rm -f $N $C >/dev/null 2>&1; rm -rf $D; say STOPPED
