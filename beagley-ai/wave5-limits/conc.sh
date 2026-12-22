#!/bin/bash
# Run on the BeagleY-AI as root. Usage: conc.sh N [STAGGER_S]  -> one line: N simultaneous full-clip decodes (409 frames each),
# starts STAGGER_S apart (default 1 s, the workaround for the start-up wedge), per-stream fps, aggregate fps, board temperature.
# Per-stream fps = 409 / (that stream's own end - start). Aggregate = 409*N / (last end - first start). Waits up to 120 s; never kills.
N=$1; ST=${2:-1}; CLIP=$HOME/frl-gpu/clip1080p30.mp4; FR=409
T0=$(cat /sys/class/thermal/thermal_zone0/temp); rm -f /tmp/c*.res
S=$(date +%s.%N)
for i in $(seq 1 $N); do
  ( s=$(date +%s.%N); gst-launch-1.0 -e -q filesrc location=$CLIP ! qtdemux ! h264parse ! v4l2h264dec ! fakesink sync=false >/tmp/c$i.err 2>&1; rc=$?
    e=$(date +%s.%N); echo "$s $e $rc" > /tmp/c$i.res ) &
  sleep $ST
done
for t in $(seq 1 120); do pgrep -f "gst-launch-1.0 -e -q filesrc" >/dev/null || break; sleep 1; done
STUCK=$(pgrep -f "gst-launch-1.0 -e -q filesrc" | wc -w)
T1=$(cat /sys/class/thermal/thermal_zone0/temp)
python3 - $N $FR $T0 $T1 $STUCK <<'PY'
import sys,glob
n,fr,t0,t1,stuck=map(int,sys.argv[1:6]); rows=[]
for i in range(1,n+1):
    try: s,e,rc=open(f"/tmp/c{i}.res").read().split(); rows.append((float(s),float(e),int(rc)))
    except Exception: pass
if rows:
    per=[fr/(e-s) for s,e,_ in rows]; wall=max(e for _,e,_ in rows)-min(s for s,_,_ in rows)
    print(f"N={n} done={len(rows)} stuck={stuck} per_stream_fps={' '.join(f'{p:.1f}' for p in per)} aggregate_fps={fr*len(rows)/wall:.1f} rc={[r[2] for r in rows]} temp_c={t0/1000:.1f}->{t1/1000:.1f}")
else: print(f"N={n} done=0 stuck={stuck}")
PY
