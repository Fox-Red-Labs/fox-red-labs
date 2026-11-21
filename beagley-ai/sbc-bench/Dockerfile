# sbc-bench wants Debian or Ubuntu; the Arago image is neither. Run it in a Debian
# container that shares the board's kernel (so cpu clocks, thermal zones and
# throttling are the board's own). Network use by the benchmark itself is unchanged.
FROM debian:bookworm-slim
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
    curl wget ca-certificates procps sysstat lm-sensors gcc g++ make build-essential \
    p7zip-full openssl bc gawk iproute2 pciutils usbutils lsb-release util-linux kmod hdparm \
    && rm -rf /var/lib/apt/lists/*
# sbc-bench posts its full log to a public paste site with curl -F. Block only that call.
RUN mv /usr/bin/curl /usr/bin/curl.real && printf '%s\n' '#!/bin/sh' \
    'case "$*" in *"-A sbc-bench"*"-F "*) echo "upload blocked" >&2; exit 22;; esac' \
    'exec /usr/bin/curl.real "$@"' > /usr/bin/curl && chmod +x /usr/bin/curl
