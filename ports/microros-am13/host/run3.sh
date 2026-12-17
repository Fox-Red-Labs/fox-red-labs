#!/bin/bash
# run3.sh <probe serial> <log folder>: start the bridge and agent, run proof.py three times (each: 60 s counter, 100 echoes, 10 service calls, 3 resets), stop the agent. The board must already run the image.
HERE="$(cd "$(dirname "$0")" && pwd)"; SER="$1"; OUT="$2"; mkdir -p "$OUT"
"$HERE/run_agent.sh" "$SER" "$OUT/agent-session"
sleep 40   # agent container installs socat and the example_interfaces package, then starts
for i in 1 2 3; do "$HERE/run_proof.sh" "$OUT/run$i.txt" > /dev/null; done
docker logs mr-agent > "$OUT/agent.log" 2>&1
"$HERE/stop_agent.sh" "$OUT/agent-session" > "$OUT/bridge-exit.txt" 2>&1
