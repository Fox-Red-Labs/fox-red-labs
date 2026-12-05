#!/bin/bash
# Runs inside linux/amd64 Debian: /sdk is the mmWave L SDK (read-only), /work holds <demo>/<variant>/.../ti-arm-clang/*.out
set -e
T=/sdk/tools/boot
DFP=/sdk/firmware/mmwave_dfp/rfsfirmware
for out in $(find /work -path '*ti-arm-clang/*.release.out'); do
  d=$(dirname "$out"); n=$(basename "$out" .out)
  case "$d" in *xwrL14xx-evm*) rfs=xWRL1432;; *xwrL64xx-aop*) rfs=xWRL6432_AOP;; *xwrL64xx-wcsp*) rfs=xWRL6432_WCSP;; *) rfs=xWRL6432;; esac
  cd "$d"
  $T/multicoreImageGen/MulticoreImageGen LE 0 0x400000 0 "$n.appimage" 0x35510000 "${n}_rprc.bin" 0xb5510000 $DFP/$rfs/mmwave_rfs_patch_rprc.bin > /dev/null
  $T/crcMulticoreImageGen/crcMulticoreimage "$n.appimage" "${n}_temp.appimage" > /dev/null
  $T/appendBinCrc/appendBinCrc "$n.appimage" > /dev/null
  rm -f "${n}_temp.appimage" "${n}_rprc.bin"
  echo "$d $(stat -c %s "$n.appimage") rfs=$rfs"
done
