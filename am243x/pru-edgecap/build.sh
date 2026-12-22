#!/bin/bash
# Build the PRU edge-capture bench (am243x/pru-edgecap): gen.asm (PRU0) and cap.asm (RTU_PRU0) with the PRU compiler, then the R5F host
# inside a copy of the SDK's pru_io example. Output: $O/frl_edgecap.out for am243x/tools/ram_capture.py. Needs ~/ti/ti-cgt-pru_2.3.3 and the MCU+ SDK (am243x/README.md).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; AM="$HERE/.."
SDK=$HOME/ti/mcu_plus_sdk_am243x_12_01_00_33; P=$HOME/ti/ti-cgt-pru_2.3.3
X=$SDK/examples/pru_io/frl_edgecap; GEN=${GEN:-gen}; HOSTC=${HOSTC:-host.c}   # GEN=lat HOSTC=host_lat.c builds the R5F-to-PRU latency bench
O=${O:-$HOME/tmp/_agent/runs/arrivals/am243x/edgecap}; mkdir -p $O
if [ ! -d $X ]; then
  cp -R $SDK/examples/pru_io/empty $X; rm -rf $X/am243x-evm $X/firmware/am243x-evm
  grep -rl "pru_io/empty" $X --include=makefile | xargs sed -i.b 's#pru_io/empty#pru_io/frl_edgecap#g'; find $X -name "*.b" -delete
fi
cp $HERE/$HOSTC $X/empty_example.c
B=$O/pru; mkdir -p $B
mk() { # name, IMEM length
  cat > $B/$1.cmd <<EOT
-e main
MEMORY
{
    PAGE 0:
      IMEM : org = 0x00000000 len = $2
}
SECTIONS { .text > IMEM, PAGE 0 }
EOT
  ( cd $B && $P/bin/clpru -v4 --include_path=$P/include --endian=little -fr=$B -c $HERE/$1.asm \
    && $P/bin/clpru -v4 -z -i$P/lib -m $1.map -o $1.out $1.obj $B/$1.cmd \
    && $P/bin/hexpru --diag_wrap=off --array --array:name_prefix=$3 -o $X/firmware/am243x-lp/$4 $1.out )
}
( mk $GEN 0x3000 GenFirmware gen_bin.h && mk cap 0x2000 CapFirmware cap_bin.h ) > $O/pru_fw.log 2>&1 || { echo "PRU firmware build failed: $O/pru_fw.log"; exit 1; }
"$AM/tools/build_sdk_example.sh" $X/am243x-lp/r5fss0-0_freertos | tee $O/host_build.txt
cp $X/am243x-lp/r5fss0-0_freertos/ti-arm-clang/empty_pru_io.release.out $O/frl_edgecap.out
