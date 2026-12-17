#!/bin/bash
# Three fresh RAM loads of the Mongoose image, each with every check. PY must have pyserial.
#   FRL_PROBE=<probe serial> PY=<python> ports/mongoose-am243/host/run3.sh   (build first: MQTT_URL=mqtt://<computer address>:1883 ports/mongoose-am243/build.sh mongoose)
HERE="$(cd "$(dirname "$0")" && pwd)"
for i in 1 2 3; do "${PY:-python3}" "$HERE/mg_host.py" "$HERE/../out/mongoose/mongoose.out" "proof-run$i" --outdir "$HERE/../logs"; echo "run $i exit $?"; done
