#!/bin/bash
# From the Mac: web UI 200, status API, a DNS answer from the board, and a custom blocking rule that changes an answer.
# Only queries addressed to the board; the Mac's resolver and the router are not changed.
W=http://$BOARD_IP:8081; A="-u frl:frl-test-pass-1"
curl -s -o /dev/null -w "UI http=%{http_code}\n" -m 10 $W/login.html
curl -s -m 10 $A $W/control/status | python3 -c 'import sys,json; d=json.load(sys.stdin); print("STATUS version="+d["version"], "running="+str(d["running"]), "dns_port="+str(d["dns_port"]))'
echo "DIG_BEFORE example.com: $(dig +short +time=5 @$BOARD_IP example.com | head -2 | tr '\n' ' ')"
curl -s -m 10 $A -X POST -H 'Content-Type: application/json' -d '{"rules":["||example.org^"]}' $W/control/filtering/set_rules -w "SET_RULES http=%{http_code}\n"
sleep 3
curl -s -m 10 $A $W/control/filtering/status | python3 -c 'import sys,json; d=json.load(sys.stdin); print("FILTERING enabled="+str(d["enabled"]), "user_rules="+str(d["user_rules"]))'
curl -s -m 10 $A "$W/control/filtering/check_host?name=example.org" | head -c 300; echo
echo "DIG_BLOCKED example.org: $(dig +short +time=5 @$BOARD_IP example.org | tr '\n' ' ')"
R=$(dig +short +time=5 @$BOARD_IP example.org | head -1)
curl -s -m 10 $A "$W/control/querylog?limit=3" | python3 -c 'import sys,json; d=json.load(sys.stdin); print("QUERYLOG", [(e["question"]["name"], e.get("reason")) for e in d["data"]])'
[ "$R" = "0.0.0.0" ] && echo "CHECK OK blocked name answers 0.0.0.0" || echo "CHECK FAIL blocked answer=$R"
