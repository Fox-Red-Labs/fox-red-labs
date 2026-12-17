#!/bin/bash
# stop_agent.sh <log file>: stop the agent container and the serial bridge that run_agent.sh started (by container name and pid file only).
LOG="${1:?log file}"; docker rm -f mr-agent >/dev/null 2>&1
[ -f "$LOG.bridge.pid" ] && kill "$(cat "$LOG.bridge.pid")" 2>/dev/null; sleep 1; cat "$LOG.bridge" | tail -3
