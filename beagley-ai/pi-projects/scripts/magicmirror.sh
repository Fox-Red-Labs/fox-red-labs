#!/bin/bash
# MagicMirror² in server-only mode, community image karsten13/magicmirror (the one the docs' container pointers use), port 8080.
source /root/frl-pi/lib.sh
IMG=karsten13/magicmirror:latest; N=frl-mm
docker rm -f $N >/dev/null 2>&1
say "SYSTEM_USED_MB_BASELINE $(used_mb)"
pull $IMG || exit 1
say "VERSION $(docker image inspect --format '{{index .Config.Labels "org.opencontainers.image.version"}}' $IMG) $(docker run --rm --entrypoint node $IMG -v)"
D=/root/containers/frl-mm; rm -rf $D; mkdir -p $D/config
# only the config folder is mounted; the default modules are served from /defaultmodules/<name>/<name>.js
# remote access per the docs: address 0.0.0.0 and an empty whitelist; clock and compliments need no network
cat > $D/config/config.js <<'EOF'
let config = {
  address: "0.0.0.0", port: 8080, basePath: "/", ipWhitelist: [], language: "en", timeFormat: 24, units: "metric",
  modules: [
    { module: "clock", position: "top_left" },
    { module: "compliments", position: "lower_third" }
  ]
};
if (typeof module !== "undefined") { module.exports = config; }
EOF
mark_start
docker run -d --name $N -p 8080:8080 -v $D/config:/opt/magic_mirror/config $IMG npm run server >/dev/null
wait_http http://127.0.0.1:8080/ '^200'
measure $N
health_window
docker logs $N 2>&1 | tail -12
docker rm -f $N >/dev/null; rm -rf $D; say STOPPED
