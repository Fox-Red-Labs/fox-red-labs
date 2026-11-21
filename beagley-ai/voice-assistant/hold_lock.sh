#!/bin/sh
# Hold the board's heavy-work lock for N seconds while a Mac-side client runs, and wait until it is held.
#   hold_lock.sh 240        (the lock is released by itself when the time is up)
N=${1:-240}
ssh beagley "rm -f /root/voice/lockheld; nohup flock /run/frl-heavy.lock sh -c 'touch /root/voice/lockheld; sleep $N; rm -f /root/voice/lockheld' >/dev/null 2>&1 &"
until ssh beagley 'test -f /root/voice/lockheld'; do sleep 3; done; echo "lock held for $N s"
