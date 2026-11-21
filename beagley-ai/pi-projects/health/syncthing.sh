#!/bin/bash
# From the Mac: GUI 200, noauth health, then an authenticated REST call with the API key from the container's config.
B=http://$BOARD_IP:8384
curl -s -o /dev/null -w "GUI http=%{http_code}\n" -m 10 $B/
echo "NOAUTH_HEALTH $(curl -s -m 10 $B/rest/noauth/health)"
KEY=$(ssh beagley "grep -o '<apikey>[^<]*' /root/containers/frl-syncthing/config/config.xml | cut -d'>' -f2")
curl -s -m 10 -H "X-API-Key: $KEY" $B/rest/system/status | python3 -c 'import sys,json; d=json.load(sys.stdin); print("SYSTEM_STATUS myID="+d["myID"][:7]+"... goroutines="+str(d["goroutines"]))'
curl -s -m 10 -H "X-API-Key: $KEY" $B/rest/system/version
echo
curl -s -m 10 -H "X-API-Key: $KEY" $B/rest/config/folders | python3 -c 'import sys,json; d=json.load(sys.stdin); print("DEFAULT_FOLDERS", [f["id"] for f in d]); print("CHECK OK")'
