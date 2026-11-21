#!/bin/bash
# step.sh <label> <command...> : take the shared lock, check load, log temps before and after, run.
LOCK=${LOCK:-/run/frl-heavy.lock}
HERE=$(cd "$(dirname "$0")" && pwd)
label=$1; shift
exec flock "$LOCK" bash -c '
  "$0/guard.sh" before "$1"
  start=$(date +%s)
  "${@:2}"; rc=$?
  echo "[run $1] exit $rc after $(( $(date +%s) - start )) s"
  "$0/guard.sh" after "$1"
  exit $rc' "$HERE" "$label" "$@"
