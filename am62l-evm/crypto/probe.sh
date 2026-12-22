#!/bin/sh
echo "== kernel config"; zcat /proc/config.gz 2>/dev/null | grep -E 'CONFIG_CRYPTO_(DEV_TI|USER_API|DEV_SA|SHA256_ARM64|AES_ARM64|GHASH_ARM64|SHA2_ARM64|HW_RANDOM|DEV_K3)|CONFIG_HW_RANDOM|CRYPTO_USER_API'
echo "== platform drivers"; ls /sys/bus/platform/drivers | grep -i -E 'sa2ul|sa3ul|k3|rng|trng|crypto|tifs|sec'
echo "== /proc/crypto drivers for the three algorithms"
awk '/^name/{n=$3} /^driver/{d=$3} /^priority/{p=$3} /^type/{t=$3; if (n ~ /^(cbc\(aes\)|gcm\(aes\)|sha256|ctr\(aes\))$/) print n, d, "prio="p, t}' /proc/crypto
echo "== hwrng"; cat /sys/class/misc/hw_random/rng_available /sys/class/misc/hw_random/rng_current 2>&1; ls -l /dev/hwrng /dev/crypto 2>&1
echo "== tools"; which openssl cryptsetup rngtest rng-tools python3; openssl version; openssl list -providers 2>&1 | head; openssl engine -t 2>&1 | head
echo "== dmesg"; dmesg | grep -i -E 'sa2ul|sa3ul|crypto|rng|tifs' | head -20
