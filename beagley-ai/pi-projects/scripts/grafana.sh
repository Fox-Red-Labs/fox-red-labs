#!/bin/bash
# Grafana + InfluxDB 2 + Telegraf, the usual Pi monitoring stack, three docker run commands on one network.
source /root/frl-pi/lib.sh
N=frl-mon
for c in $N-grafana $N-influx $N-telegraf; do docker rm -f $c >/dev/null 2>&1; done
docker network rm $N >/dev/null 2>&1; docker network create $N >/dev/null
say "SYSTEM_USED_MB_BASELINE $(used_mb)"
s=$(ts)
pull influxdb:2 || exit 1
pull telegraf:latest || exit 1
pull grafana/grafana-oss:latest || exit 1
say "PULL_TOTAL secs=$(el $s $(ts))"
for i in influxdb:2 telegraf:latest grafana/grafana-oss:latest; do say "IMAGE $i $(docker image inspect --format '{{.Size}}' $i) bytes"; done
say "VERSION grafana $(docker image inspect --format '{{index .Config.Labels "org.opencontainers.image.version"}}' grafana/grafana-oss:latest) influxdb $(docker image inspect --format '{{index .Config.Labels "org.opencontainers.image.version"}}' influxdb:2) telegraf $(docker image inspect --format '{{index .Config.Labels "org.opencontainers.image.version"}}' telegraf:latest)"
D=/root/containers/frl-mon; rm -rf $D; mkdir -p $D/grafana/prov $D/telegraf $D/influx
chmod -R 777 $D/grafana $D/influx
cat > $D/telegraf/telegraf.conf <<'EOF'
[agent]
  interval = "5s"
  flush_interval = "5s"
[[inputs.cpu]]
  percpu = false
  totalcpu = true
[[inputs.mem]]
[[outputs.influxdb_v2]]
  urls = ["http://frl-mon-influx:8086"]
  token = "frl-test-token"
  organization = "frl"
  bucket = "pi"
EOF
cat > $D/grafana/prov/ds.yaml <<'EOF'
apiVersion: 1
datasources:
  - name: influx
    uid: influx
    type: influxdb
    access: proxy
    url: http://frl-mon-influx:8086
    jsonData: {version: Flux, organization: frl, defaultBucket: pi}
    secureJsonData: {token: frl-test-token}
EOF
mark_start
docker run -d --name $N-influx --network $N -p 8086:8086 -v $D/influx:/var/lib/influxdb2 \
  -e DOCKER_INFLUXDB_INIT_MODE=setup -e DOCKER_INFLUXDB_INIT_USERNAME=frl -e DOCKER_INFLUXDB_INIT_PASSWORD=frl-test-pass-1 \
  -e DOCKER_INFLUXDB_INIT_ORG=frl -e DOCKER_INFLUXDB_INIT_BUCKET=pi -e DOCKER_INFLUXDB_INIT_ADMIN_TOKEN=frl-test-token influxdb:2 >/dev/null
wait_http http://127.0.0.1:8086/health '^200'
docker run -d --name $N-telegraf --network $N -v $D/telegraf/telegraf.conf:/etc/telegraf/telegraf.conf:ro telegraf:latest >/dev/null
docker run -d --name $N-grafana --network $N -p 3000:3000 -v $D/grafana/prov:/etc/grafana/provisioning/datasources:ro \
  -e GF_SECURITY_ADMIN_PASSWORD=frl-test-pass-1 grafana/grafana-oss:latest >/dev/null
wait_http http://127.0.0.1:3000/api/health '^200'
say "STACK_UP_SECS $(el $T0 $(ts)) (influx first answer, telegraf, grafana first answer)"
measure $N-grafana $N-influx $N-telegraf
health_window
docker logs $N-telegraf 2>&1 | tail -5
for c in $N-grafana $N-influx $N-telegraf; do docker rm -f $c >/dev/null; done
docker network rm $N >/dev/null; rm -rf $D; say STOPPED
