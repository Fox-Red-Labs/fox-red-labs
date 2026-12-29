#!/bin/bash
# Build: ./build.sh [outdir] [baud]   (baud is the single build-time define USART_BAUD, default 115200; a bare number is the baud)
# With an outdir it builds in a copy there and writes <outdir>/usart_dma.out; without one it builds in ticlang/.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=""; BAUD=115200
if [[ "${1:-}" =~ ^[0-9]+$ ]]; then BAUD=$1; else OUT=${1:-}; BAUD=${2:-115200}; fi
[ -z "$OUT" ] || { mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd); }
if [ -n "$OUT" ]; then
  T=$OUT/tree; rm -rf "$T"; mkdir -p "$T/boards/mspm33c321a"
  cp -R "$HERE/ticlang" "$HERE/src" "$HERE/usart_dma_rx_idle_tx.syscfg" "$T/boards/mspm33c321a/"
  ln -s "$HERE/../../common" "$T/common"
  cd "$T/boards/mspm33c321a/ticlang"
else
  cd "$HERE/ticlang"
fi
SDK=/Applications/ti/mspm33_sdk_1_04_00_00
CC=/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS
SC=/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh
rm -f *.obj *.out *.map
make MSPM33_SDK_INSTALL_DIR=$SDK SYSCONFIG_TOOL=$SC TICLANG_ARMCOMPILER=$CC GCC_ARMCOMPILER= USART_BAUD=$BAUD
grep -E '^ +(BCR_CONFIG|BSL_CONFIG) ' usart_dma_rx_idle_tx.map
$CC/bin/tiarmsize usart_dma_rx_idle_tx.out
[ -z "$OUT" ] || cp usart_dma_rx_idle_tx.out "$OUT/usart_dma.out"
