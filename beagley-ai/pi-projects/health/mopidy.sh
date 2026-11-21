#!/bin/bash
# From the Mac: web page 200, JSON-RPC core.get_version, then build a tracklist and read it back, and the MPD port answers.
B=http://$BOARD_IP:6680
curl -s -o /dev/null -w "WEB http=%{http_code}\n" -m 10 $B/mopidy/
rpc(){ local p="$2"; [ -z "$p" ] && p='{}'; curl -s -m 20 -H 'Content-Type: application/json' -d "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"$1\",\"params\":$p}" $B/mopidy/rpc; echo; }
echo "get_version  $(rpc core.get_version)"
echo "add_track    $(rpc core.tracklist.add '{"uris":["file:///nonexistent.mp3"]}')"
echo "tracklist    $(rpc core.tracklist.get_length)"
echo "playback     $(rpc core.playback.get_state)"
echo "MPD_BANNER $(python3 - <<PY
import socket
s=socket.create_connection(("$BOARD_IP",6600),timeout=5); print(s.recv(100).decode().strip())
PY
)"
rpc core.get_version | python3 -c 'import sys,json; assert json.load(sys.stdin)["result"]; print("CHECK OK")'
