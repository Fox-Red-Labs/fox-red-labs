#!/bin/bash
# From the Mac: wg-easy API creates a client, a client container on the same board (userspace WireGuard) brings the
# tunnel up to the server container through the board's own address, then pings the server's tunnel address.
P=10.8.0
B=http://$BOARD_IP:51821; A="-u frl:Frl-test-pass-1"
curl -s -o /dev/null -w "UI http=%{http_code}\n" -m 10 $B/
curl -s -m 20 $A $B/api/client | python3 -c 'import sys,json; d=json.load(sys.stdin); print("clients:", [c.get("name") for c in d])'  # names only, never keys
curl -s -m 20 $A -X POST -H 'Content-Type: application/json' -d '{"name":"frl-client","expiresAt":null}' $B/api/client -w "\nCREATE http=%{http_code}\n"
ID=$(curl -s -m 20 $A $B/api/client | python3 -c 'import sys,json; d=json.load(sys.stdin); print(d[0]["id"])')
echo "CLIENT_ID $ID"
curl -s -m 20 $A $B/api/client/$ID/configuration > ${TMPDIR:-/tmp}/frl-wg-client.conf
sed -E 's/^(PrivateKey|PresharedKey) = .*/\1 = <hidden>/' ${TMPDIR:-/tmp}/frl-wg-client.conf
scp -q ${TMPDIR:-/tmp}/frl-wg-client.conf beagley:/root/frl-pi/wg-client.conf
rm -f ${TMPDIR:-/tmp}/frl-wg-client.conf
ssh beagley 'P=10.8.0; cd /root/frl-pi; docker rm -f frl-wgclient >/dev/null 2>&1
sed -i -e "/^DNS/d" -e "s#^AllowedIPs.*#AllowedIPs = ${P}.0/24#" /root/frl-pi/wg-client.conf
docker run -d --name frl-wgclient --cap-add NET_ADMIN --device /dev/net/tun --sysctl net.ipv4.conf.all.src_valid_mark=1 --sysctl net.ipv6.conf.all.disable_ipv6=0 -e WG_QUICK_USERSPACE_IMPLEMENTATION=wireguard-go -e WG_I_PREFER_BUGGY_USERSPACE_TO_POLISHED_KERNEL_MODULE=1 -v /root/frl-pi/wg-client.conf:/etc/wireguard/wg0.conf --entrypoint sleep ghcr.io/wg-easy/wg-easy:15 600 >/dev/null
docker exec frl-wgclient sh -c "wg-quick up wg0 2>&1 | tail -8; sleep 3; wg show wg0 | grep -E \"endpoint|latest handshake|transfer\"; ping -c 5 -W 2 $P.1"
docker exec frl-wgclient sh -c "wget -q -O /dev/null -T 5 http://$P.1:51821/ && echo HTTP_OVER_TUNNEL_OK"
echo "SERVER_SIDE:"; docker exec frl-wg wg show | grep -E "peer|latest handshake|transfer"
docker rm -f frl-wgclient >/dev/null; rm -f /root/frl-pi/wg-client.conf'
