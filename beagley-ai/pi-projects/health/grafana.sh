#!/bin/bash
# From the Mac: Grafana health, then a Flux query through Grafana's datasource proxy that reads Telegraf's cpu data from InfluxDB.
G=http://$BOARD_IP:3000
curl -s -m 10 $G/api/health; echo
curl -s -m 10 -o /dev/null -w "INFLUX_HEALTH http=%{http_code}\n" http://$BOARD_IP:8086/health
curl -s -m 10 -u admin:frl-test-pass-1 $G/api/datasources | python3 -c 'import sys,json; print("DATASOURCES", [(d["name"],d["type"]) for d in json.load(sys.stdin)])'
Q='{"queries":[{"refId":"A","datasource":{"uid":"influx","type":"influxdb"},"query":"from(bucket:\"pi\") |> range(start:-2m) |> filter(fn:(r)=>r._measurement==\"cpu\" and r._field==\"usage_idle\" and r.cpu==\"cpu-total\") |> mean()","queryType":"flux"}],"from":"now-5m","to":"now"}'
R=$(curl -s -m 30 -u admin:frl-test-pass-1 -H 'Content-Type: application/json' -d "$Q" $G/api/ds/query)
echo "$R" | python3 -c '
import sys,json
d=json.load(sys.stdin)
f=d["results"]["A"]["frames"][0]["data"]["values"]
print("GRAFANA_FLUX_RESULT", f)
v=f[-1][0]
assert 0 <= v <= 100
print("CHECK OK cpu usage_idle mean = %.2f percent" % v)'
