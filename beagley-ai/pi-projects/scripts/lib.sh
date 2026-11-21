#!/bin/bash
# Shared helpers, run ON the board. Sourced by <project>.sh. One project at a time.
BOARD_IP=${BOARD_IP:?set BOARD_IP to the board address}
cpu(){ awk '/^cpu /{print $2+$3+$4+$7+$8+$9, $2+$3+$4+$5+$6+$7+$8+$9}' /proc/stat; }
used_mb(){ free -m | awk '/Mem/{print $3}'; }
ts(){ date +%s.%N; }
el(){ echo "$1 $2" | awk '{printf "%.1f",$2-$1}'; }
say(){ echo "$*"; }
pull(){ # pull IMAGE ; prints PULL line
  local img=$1 s e rc
  s=$(ts); docker pull -q "$img" >/dev/null 2>/tmp/pull.err; rc=$?; e=$(ts)
  say "PULL $img rc=$rc secs=$(el $s $e) bytes=$(docker image inspect --format '{{.Size}}' "$img" 2>/dev/null) arch=$(docker image inspect --format '{{.Architecture}}' "$img" 2>/dev/null) digest=$(docker image inspect --format '{{index .RepoDigests 0}}' "$img" 2>/dev/null)"
  [ $rc -ne 0 ] && { cat /tmp/pull.err; return 1; }
  return 0
}
mark_start(){ T0=$(ts); }
wait_http(){ # wait_http URL [regex of accepted codes, default any 2xx/3xx] [timeout s]
  local url=$1 ok=${2:-'^[23]'} to=${3:-900} code
  while :; do
    code=$(curl -s -o /dev/null -m 3 -w '%{http_code}' "$url")
    [[ "$code" =~ $ok ]] && break
    [ "$(echo "$(ts) $T0 $to" | awk '{print ($1-$2>$3)}')" = 1 ] && { say "FIRST_ANSWER_TIMEOUT last_http=$code"; return 1; }
    sleep 1
  done
  say "FIRST_ANSWER http=$code secs=$(el $T0 $(ts)) url=$url"
}
cg_usec(){ local t=0 id u; for n in "$@"; do id=$(docker inspect --format '{{.Id}}' $n); u=$(awk '/^usage_usec/{print $2}' /sys/fs/cgroup/system.slice/docker-$id.scope/cpu.stat 2>/dev/null); t=$((t+${u:-0})); done; echo $t; }
measure(){ # measure NAME... : settle 120 s, docker stats, host CPU 30 s, system used
  say "SETTLING 120 s"; sleep 120
  docker stats --no-stream --format 'STATS {{.Name}} cpu={{.CPUPerc}} mem={{.MemUsage}}' "$@"
  docker stats --no-stream --format '{{.MemUsage}}' "$@" | awk '{v=$1; u=v; gsub(/[0-9.]/,"",u); n=v+0; if(u=="GiB")n*=1024; else if(u=="KiB")n/=1024; else if(u=="B")n/=1048576; t+=n} END{printf "CONTAINER_RAM_MB_TOTAL %.0f\n", t}'
  local b0 t0 b1 t1 c0 c1 id; c0=$(cg_usec "$@"); read b0 t0 < <(cpu); sleep 30; read b1 t1 < <(cpu); c1=$(cg_usec "$@")
  say "CONTAINER_CPU_30s_of_one_core $(echo "$c0 $c1" | awk '{printf "%.2f", ($2-$1)/30000000*100}')% (cgroup usage_usec, sum of $*)"
  say "HOST_CPU_30s_busy $(( 100*(b1-b0)/(t1-t0) ))% idle $(( 100-100*(b1-b0)/(t1-t0) ))% (all 4 cores, whole host)"
  say "SYSTEM_USED_MB $(used_mb)"
}
health_window(){ # let the Mac run its health check, then continue
  rm -f /tmp/frl-health-done; say "READY_FOR_HEALTH"
  for i in $(seq 1 600); do [ -f /tmp/frl-health-done ] && break; sleep 1; done
  say "HEALTH_WINDOW_CLOSED"
}
