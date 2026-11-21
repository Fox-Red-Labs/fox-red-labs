#!/bin/bash
# From the Mac: /health, public system info, then the first-run wizard API (set a user, complete the wizard), then an authenticated call.
B=http://$BOARD_IP:8096
echo "HEALTH $(curl -s -m 10 $B/health)"
curl -s -m 10 $B/System/Info/Public | python3 -c 'import sys,json; d=json.load(sys.stdin); print("INFO version="+d["Version"], "os="+d["OperatingSystem"], "wizard_done="+str(d["StartupWizardCompleted"]))'
curl -s -o /dev/null -w "WEB http=%{http_code}\n" -m 10 $B/web/
H='Content-Type: application/json'
curl -s -o /dev/null -w "WIZARD_CONFIG http=%{http_code}\n" -m 20 -X POST -H "$H" -d '{"UICulture":"en-US","MetadataCountryCode":"US","PreferredMetadataLanguage":"en"}' $B/Startup/Configuration
curl -s -m 20 $B/Startup/User >/dev/null
curl -s -o /dev/null -w "WIZARD_USER http=%{http_code}\n" -m 20 -X POST -H "$H" -d '{"Name":"frl","Password":"frl-test-pass-1"}' $B/Startup/User
curl -s -o /dev/null -w "WIZARD_COMPLETE http=%{http_code}\n" -m 20 -X POST $B/Startup/Complete
AUTH='MediaBrowser Client="frl", Device="mac", DeviceId="frl-check", Version="1"'
T=$(curl -s -m 20 -X POST -H "$H" -H "Authorization: $AUTH" -d '{"Username":"frl","Pw":"frl-test-pass-1"}' $B~ | python3 -c 'import sys,json; print(json.load(sys.stdin)["AccessToken"])')
echo "TOKEN_LEN ${#T}"
curl -s -m 20 -H "Authorization: $AUTH, Token=\"$T\"" $B/System/Info | python3 -c 'import sys,json; d=json.load(sys.stdin); print("AUTHED_INFO server="+d["ServerName"], "arch="+d.get("SystemArchitecture","?"), "version="+d["Version"]); print("CHECK OK")'
