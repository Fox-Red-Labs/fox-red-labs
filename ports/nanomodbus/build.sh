#!/bin/bash
# One command: bash build.sh        Modbus RTU server for the LP-MSPM0G3507 with only the 8 function codes the test uses
#              FULL=1 bash build.sh  the same with every server function code nanoMODBUS has
# nanoMODBUS comes from ../../third-party/nanomodbus, unedited; the library is configured with -D flags only.
# SDK, SysConfig and TC default to TI's install folders on macOS; set them to use other copies.
set -e
cd "$(dirname "$0")"
SDK=${SDK:-/Applications/ti/mspm0_sdk_2_11_00_07}
TC=${TC:-/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS}
SYSCFG=${SYSCFG:-/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh}
NM=../../third-party/nanomodbus
if [ -n "$FULL" ]; then O=out/full; NMFLAGS="-DNMBS_CLIENT_DISABLED"; else O=out/g3507
  NMFLAGS="-DNMBS_CLIENT_DISABLED -DNMBS_SERVER_READ_FILE_RECORD_DISABLED -DNMBS_SERVER_WRITE_FILE_RECORD_DISABLED \
 -DNMBS_SERVER_READ_DEVICE_IDENTIFICATION_DISABLED -DNMBS_SERVER_READ_WRITE_REGISTERS_DISABLED -DNMBS_STRERROR_DISABLED"; fi
mkdir -p $O; rm -f $O/*.obj
$SYSCFG --compiler ticlang --product "$SDK/.metadata/product.json" --output $O app/modbus_server.syscfg >$O/sysconfig.log 2>&1
# the SDK's linker file with a 1 kB stack instead of 512 bytes (the library keeps a 250-byte bit buffer on the stack)
sed 's/--stack_size=512/--stack_size=1024/' $O/device_linker.cmd > $O/modbus_linker.cmd
CC="$TC/bin/tiarmclang"
CF="-O2 -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -gdwarf-3 @$O/device.opt \
 -I$O -Iapp -I$NM -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source $NMFLAGS"
for f in $SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c app/main.c app/nmbs_platform.c $NM/nanomodbus.c $O/ti_msp_dl_config.c; do
  $CC $CF -c $f -o $O/$(basename ${f%.c}).obj
done
$CC -Wl,-u,_c_int00 $O/*.obj -ldevice.cmd.genlibs -L"$SDK/source" -L$O $O/modbus_linker.cmd \
  -Wl,-m,$O/modbus.map -Wl,--rom_model -Wl,--warn_sections -L"$TC/lib" -llibc.a -o $O/modbus.out
"$TC/bin/tiarmsize" $O/modbus.out
