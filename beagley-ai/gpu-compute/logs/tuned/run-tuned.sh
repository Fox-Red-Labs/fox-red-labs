# Mac-side driver for job 06 (kernel work at the governor's clocks; no GPU clock node exists to pin)
. $HOME/tmp/_agent/bench-queue/beagley-ai/common.sh
O=$B/gpu-compute/logs/tuned
cool_wait 55 >/dev/null; bssh 'cd /root/frl-gpu && timeout 300 ./bench_cl 1024 gemm' > $O/control-before.log 2>&1
cool_wait 55 >/dev/null; bssh 'cd /root/frl-gpu && timeout 300 ./bench_cl 1024 conv' > $O/control-conv.log 2>&1
for n in 512 1024 2048; do cool_wait 55 >/dev/null; bssh "cd /root/frl-gpu && timeout 500 ./bench_tuned $n" > $O/tuned-$n.log 2>&1; echo "rc=$? N=$n" >> $O/tuned-rc.log; bssh 'dmesg | tail -40 | grep -i -E "pvr|rogue|fail|error" | tail -3' >> $O/dmesg-after.log; done
echo ALLDONE >> $O/tuned-rc.log
