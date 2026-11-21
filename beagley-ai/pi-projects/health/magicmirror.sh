#!/bin/bash
# From the Mac: page 200, the config the server hands to a browser, a module file, and the module list it will load.
B=http://$BOARD_IP:8080
curl -s -o /dev/null -w "PAGE http=%{http_code} bytes=%{size_download}\n" -m 20 $B/
curl -s -m 20 $B/config/ | python3 -c 'import sys,json; d=json.load(sys.stdin); print("CONFIG modules="+str([m["module"] for m in d["modules"]]), "port="+str(d["port"]))'
curl -s -o /dev/null -w "MODULE_JS /modules/default/clock/clock.js http=%{http_code}\n" -m 20 $B/modules/default/clock/clock.js
curl -s -o /dev/null -w "SOCKET_IO polling http=%{http_code}\n" -m 20 "$B/socket.io/?EIO=4&transport=polling"
echo "MODULES_IN_CONTAINER: $(ssh beagley 'docker exec frl-mm ls /opt/magic_mirror/modules | tr "\n" " "; echo; docker exec frl-mm ls /opt/magic_mirror/modules/default | head -30 | tr "\n" " "')"
for m in clock compliments; do curl -s -o /dev/null -w "DEFAULTMODULES $m http=%{http_code}\n" -m 20 $B/defaultmodules/$m/$m.js; curl -s -o /dev/null -w "MODULE $m http=%{http_code}\n" -m 20 $B/modules/default/$m/$m.js; done
echo "CHECK OK"
