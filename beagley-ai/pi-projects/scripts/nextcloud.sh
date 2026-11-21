#!/bin/bash
# Nextcloud, official docker image, SQLite (the image's default when no database is named), port 8080.
source /root/frl-pi/lib.sh
IMG=nextcloud:latest; N=frl-nextcloud
docker rm -f $N >/dev/null 2>&1
say "SYSTEM_USED_MB_BASELINE $(used_mb)"
pull $IMG || exit 1
say "VERSION $(docker image inspect --format '{{index .Config.Labels "org.opencontainers.image.version"}}' $IMG) $(docker run --rm --entrypoint php $IMG -r 'echo PHP_VERSION;' 2>&1 | tail -1)"
D=/root/containers/frl-nextcloud; rm -rf $D; mkdir -p $D
mark_start
docker run -d --name $N -p 8080:80 -v $D:/var/www/html -e SQLITE_DATABASE=nc \
  -e NEXTCLOUD_ADMIN_USER=frl -e NEXTCLOUD_ADMIN_PASSWORD=frl-test-pass-1 -e NEXTCLOUD_TRUSTED_DOMAINS="$BOARD_IP" $IMG >/dev/null
wait_http http://127.0.0.1:8080/status.php '^200' 1500
say "STATUS_JSON $(curl -s -m 5 http://127.0.0.1:8080/status.php)"
measure $N
health_window
docker logs $N 2>&1 | tail -10
docker rm -f $N >/dev/null; docker run --rm -v $D:/d debian:trixie-slim rm -rf /d/. 2>/dev/null; rm -rf $D; say STOPPED
