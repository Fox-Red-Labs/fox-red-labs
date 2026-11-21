#!/bin/bash
# From the Mac: UI 200, then deploy a flow through the admin API and call the HTTP endpoint it creates.
B=http://$BOARD_IP:1880
curl -s -o /dev/null -w "UI http=%{http_code}\n" -m 10 $B/
curl -s -m 10 $B/settings | python3 -c 'import sys,json; d=json.load(sys.stdin); print("SETTINGS version="+d.get("version","?"), "httpNodeRoot="+str(d.get("httpNodeRoot")))'
FLOW='[{"id":"t1","type":"tab","label":"frl"},
{"id":"in1","type":"http in","z":"t1","url":"/frl","method":"get","wires":[["fn1"]]},
{"id":"fn1","type":"function","z":"t1","func":"msg.payload={sum:2+3};return msg;","outputs":1,"wires":[["out1"]]},
{"id":"out1","type":"http response","z":"t1","statusCode":"200","wires":[]}]'
curl -s -o /dev/null -w "DEPLOY POST /flows http=%{http_code}\n" -m 30 -X POST -H 'Content-Type: application/json' -H 'Node-RED-Deployment-Type: full' -d "$FLOW" $B/flows
sleep 3
R=$(curl -s -m 10 $B/frl); echo "FLOW_ANSWER $R"
echo "$R" | python3 -c 'import sys,json; d=json.load(sys.stdin); assert d["sum"]==5; print("CHECK OK sum=5")'
