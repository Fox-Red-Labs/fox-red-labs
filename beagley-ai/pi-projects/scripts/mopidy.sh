#!/bin/bash
# Mopidy music server. No official image: install from the distribution's package, as the Pi guides do with apt.
# Built in a debian:trixie-slim container (already on the board). Output goes to a fake sink: no sound card is used.
source /root/frl-pi/lib.sh
N=frl-mopidy; IMG=frl-mopidy:test
docker rm -f $N >/dev/null 2>&1
say "SYSTEM_USED_MB_BASELINE $(used_mb)"
mkdir -p /root/frl-pi/mopidy-build && cd /root/frl-pi/mopidy-build
cat > Dockerfile <<'EOF'
FROM debian:trixie-slim
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends mopidy gstreamer1.0-plugins-base gstreamer1.0-plugins-good ca-certificates && rm -rf /var/lib/apt/lists/*
RUN mkdir -p /etc/mopidy && printf '[http]\nhostname = 0.0.0.0\nport = 6680\n[audio]\noutput = fakesink\n[mpd]\nhostname = 0.0.0.0\n' > /etc/mopidy/mopidy.conf
USER mopidy
CMD ["mopidy", "--config", "/etc/mopidy/mopidy.conf"]
EOF
s=$(ts); docker build -q -t $IMG . >/tmp/build.out 2>&1; rc=$?
say "BUILD rc=$rc secs=$(el $s $(ts)) size_bytes=$(docker image inspect --format '{{.Size}}' $IMG 2>/dev/null)"
[ $rc -ne 0 ] && { tail -20 /tmp/build.out; exit 1; }
say "VERSION $(docker run --rm $IMG mopidy --version)"
mark_start
docker run -d --name $N -p 6680:6680 -p 6600:6600 $IMG >/dev/null
wait_http http://127.0.0.1:6680/mopidy/ '^2' 300
measure $N
health_window
docker logs $N 2>&1 | tail -12
docker rm -f $N >/dev/null; docker rmi $IMG >/dev/null; say STOPPED
