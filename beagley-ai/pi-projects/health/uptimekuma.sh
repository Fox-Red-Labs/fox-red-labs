#!/bin/bash
# From the Mac: UI 200, entry-page API, then (if python-socketio is available) the first-run setup and a
# real HTTP monitor over the socket.io API, read back as "up".
B=http://$BOARD_IP:3001
curl -s -o /dev/null -w "UI http=%{http_code}\n" -m 10 $B/
echo "ENTRY_PAGE $(curl -s -m 10 $B/api/entry-page)"
# v2 starts in a database-choice step; the browser wizard posts this same body for "SQLite"
if curl -s -m 10 $B/api/entry-page | grep -q setup-database; then
  echo "DB_SETUP $(curl -s -m 60 -X POST -H 'Content-Type: application/json' -d '{"dbConfig":{"type":"sqlite"}}' $B/setup-database)"
  for i in $(seq 1 60); do sleep 2; E=$(curl -s -m 5 $B/api/entry-page); echo "$E" | grep -q setup-database || break; done
  echo "ENTRY_PAGE_AFTER $E"
fi
V=${TMPDIR:-/tmp}/frl-venv
[ -d $V ] || { python3 -m venv $V && $V/bin/pip -q install 'python-socketio[client]' websocket-client requests >/dev/null 2>&1; }
$V/bin/python - <<PY
import socketio, time, sys
sio = socketio.Client(); ev = {}
sio.on('monitorList', lambda d: ev.__setitem__('list', d))
sio.on('heartbeat', lambda d: ev.__setitem__('hb', d))
sio.connect("$B", transports=['websocket'])
time.sleep(4)  # the server registers its handlers a moment after the socket opens
r = {}
sio.emit('setup', ('frl','Frl-test-pass-1'), callback=lambda x: r.__setitem__('setup', x))
for _ in range(600):
    if 'setup' in r: break
    time.sleep(.2)
print("SETUP", r.get('setup'))
time.sleep(1)
sio.emit('login', {'username':'frl','password':'Frl-test-pass-1','token':''}, callback=lambda x: r.__setitem__('login', x))
for _ in range(600):
    if 'login' in r: break
    time.sleep(.2)
print("LOGIN ok=", r.get('login',{}).get('ok'))
mon = {'type':'http','name':'board-self','url':'http://127.0.0.1:3001/','method':'GET','interval':20,'retryInterval':20,
       'resendInterval':0,'maxretries':0,'accepted_statuscodes':['200-299'],'notificationIDList':{},'ignoreTls':False,
       'upsideDown':False,'maxredirects':10,'dns_resolve_type':'A','dns_resolve_server':'1.1.1.1','timeout':16,'conditions':[]}
sio.emit('add', mon, callback=lambda x: r.__setitem__('add', x))
for _ in range(600):
    if 'add' in r: break
    time.sleep(.2)
print("ADD_MONITOR", r.get('add'))
t = time.time()
while time.time()-t < 40 and 'hb' not in ev: time.sleep(.5)
print("HEARTBEAT", ev.get('hb'))
hb = ev.get('hb') or {}
print("CHECK", "OK status=up" if hb.get('status') == 1 else "NOT_UP")
sio.disconnect()
PY
