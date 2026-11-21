#!/bin/bash
# From the Mac: status.php says installed, login page 200, OCS capabilities with auth, WebDAV upload and read-back.
B=http://$BOARD_IP:8080; A="-u frl:frl-test-pass-1"
echo "STATUS $(curl -s -m 20 $B/status.php)"
curl -s -o /dev/null -w "LOGIN_PAGE http=%{http_code}\n" -m 30 -L $B/login
curl -s -m 30 $A -H 'OCS-APIRequest: true' "$B/ocs/v2.php/cloud/capabilities?format=json" | python3 -c 'import sys,json; d=json.load(sys.stdin); print("OCS status="+d["ocs"]["meta"]["status"], "version="+d["ocs"]["data"]["version"]["string"])'
echo "frl-nextcloud-check $(date +%s)" > /tmp/frl-nc-up.txt
curl -s -o /dev/null -w "WEBDAV_PUT http=%{http_code}\n" -m 60 $A -T /tmp/frl-nc-up.txt $B/remote.php/dav/files/frl/frl-check.txt
GOT=$(curl -s -m 60 $A $B/remote.php/dav/files/frl/frl-check.txt)
[ "$GOT" = "$(cat /tmp/frl-nc-up.txt)" ] && echo "CHECK OK webdav round trip matches" || echo "CHECK FAIL got=$GOT"
rm -f /tmp/frl-nc-up.txt
