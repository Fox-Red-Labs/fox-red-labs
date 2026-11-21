#!/bin/bash
# openssl speed, EVP, AES-256-GCM and SHA-256, 1 process and 4 processes, 3 runs each, 5 s per block size.
openssl version
grep -m1 Features /proc/cpuinfo
for n in 1 4; do for r in 1 2 3; do
  echo "=== multi=$n run=$r"
  openssl speed -elapsed -seconds 5 -multi $n -evp aes-256-gcm sha256 2>&1 | grep -iE "^(type|aes|sha|evp)"
done; done
for r in 1 2 3; do
  echo "=== armcap0 (crypto extensions off) multi=1 run=$r"
  OPENSSL_armcap=0 openssl speed -elapsed -seconds 5 -evp aes-256-gcm sha256 2>&1 | grep -iE "^(type|aes|sha|evp)"
done
