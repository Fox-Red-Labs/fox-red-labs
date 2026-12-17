#!/bin/bash
# run_proof.sh <log file>: run proof.py inside the running agent container (run_agent.sh must be up).
HERE="$(cd "$(dirname "$0")" && pwd)"
docker exec -i -e COUNTER_SECS="${COUNTER_SECS:-60}" -e NRESET="${NRESET:-3}" mr-agent bash -c 'source /opt/ros/jazzy/setup.bash; python3 -u -' < "$HERE/proof.py" > "${1:?log file}" 2>&1; tail -12 "$1"
