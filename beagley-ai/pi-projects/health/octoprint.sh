#!/bin/bash
# From the Mac: UI 200 (or wizard redirect), authenticated /api/version and /api/connection (state without a printer).
B=http://$BOARD_IP:5000; K="X-Api-Key: FRLTESTKEY0123456789ABCDEF012345"
curl -s -o /dev/null -w "UI http=%{http_code}\n" -m 20 -L $B/
curl -s -m 20 -H "$K" $B/api/version; echo
curl -s -m 20 -H "$K" $B/api/connection | python3 -c 'import sys,json; d=json.load(sys.stdin); print("CONNECTION state="+d["current"]["state"], "ports="+str(d["options"]["ports"]))'
curl -s -m 20 -H "$K" $B/api/settings | python3 -c 'import sys,json; d=json.load(sys.stdin); print("SETTINGS plugins_loaded=ok appearance="+d["appearance"]["name"]); print("CHECK OK")'
