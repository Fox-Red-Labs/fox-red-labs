#!/bin/sh
# On the board. tcrypt speed run (in-kernel crypto API; AF_ALG skcipher/aead/hash are not built into this kernel).
# usage: tc.sh MODE SEC TAG  -> /root/tc-TAG-MODE.txt (tcrypt dmesg lines + /proc/stat delta). tcrypt always
# refuses to stay loaded (EAGAIN): that is normal, the results are in dmesg.
M=$1; S=${2:-1}; T=$3; F=/root/tc-$T-$M.txt
dmesg -C; a=$(head -1 /proc/stat); t0=$(date +%s)
modprobe tcrypt mode=$M sec=$S 2>/dev/null
b=$(head -1 /proc/stat); t1=$(date +%s)
{ echo "# mode=$M sec=$S tag=$T wall_s=$((t1-t0)) drivers_loaded: $(lsmod | awk '/^dthev2/{print "dthev2"}')"; echo "# stat_before $a"; echo "# stat_after  $b"; dmesg; } > $F
echo $F
