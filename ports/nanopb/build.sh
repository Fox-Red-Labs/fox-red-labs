#!/bin/bash
# One command: bash build.sh              LP-MSPM0L1306 image            -> out/l1306/nanopb.out
#              BOARD=c1104 bash build.sh  LP-MSPM0C1104, trimmed, BUILD ONLY -> out/c1104/nanopb.out
# nanopb comes from ../../third-party/nanopb, unedited. The generated C is made here with nanopb's own generator (needs a venv with `protobuf` and `grpcio-tools`: set PYV).
# Never touches a probe or a board. SDK, SysConfig and TC default to TI's install folders on macOS.
set -e
cd "$(dirname "$0")"
BOARD=${BOARD:-l1306}
REPO="$(cd ../.. && pwd)"; tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }   # finds the tools the way frl does; FRL_MSPM0_SDK, FRL_TICLANG, FRL_SYSCONFIG or SDK, TC, SYSCFG override
SDK=${SDK:-$(tp mspm0_sdk --version 2.11.00.07 --path)}
TC=${TC:-$(tp ticlang --version 5.1.1.LTS --path)}
SYSCFG=${SYSCFG:-$(tp sysconfig --version 1.28.0)}
PYV=${PYV:-python3}
NP=../../third-party/nanopb
OPT=${OPT:--Os}
O=out/$BOARD; G=gen/$BOARD
mkdir -p $O $G; rm -f $O/*.obj
case $BOARD in
  l1306) STARTUP=startup_mspm0l130x_ticlang.c; STACK=${STACK:-1024}; EXTRA="-DLED_ACTIVE_LOW"; PROTO=proto ;;
  c1104) STARTUP=startup_mspm0c110x_ticlang.c; STACK=${STACK:-256};  EXTRA="-DNO_TEMP -DNO_SYSTICK"; PROTO=proto-c1104 ;;
  *) echo "BOARD must be l1306 or c1104"; exit 2 ;;
esac
# generated code: nanopb's generator, protoc comes from the grpcio-tools package
( cd $PROTO && $PYV ../$NP/generator/nanopb_generator.py -I . -D ../$G sensor.proto >../$O/generator.log 2>&1 )
$SYSCFG --compiler ticlang --product "$SDK/.metadata/product.json" --output $O board/$BOARD.syscfg >$O/sysconfig.log 2>&1
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" $O/device_linker.cmd > $O/linker.cmd
CC="$TC/bin/tiarmclang"
CF="$OPT -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -gdwarf-3 -ffunction-sections -fdata-sections @$O/device.opt \
 -I$O -I$G -Iboard -I$NP -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -DSTACK_BYTES=$STACK $EXTRA $CFX"
for f in $SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$STARTUP board/main.c $G/sensor.pb.c $NP/pb_common.c $NP/pb_encode.c $NP/pb_decode.c $O/ti_msp_dl_config.c; do
  $CC $CF -c $f -o $O/$(basename ${f%.c}).obj
done
$CC -Wl,-u,_c_int00 $O/*.obj -Wl,--unused_section_elimination=on -ldevice.cmd.genlibs -L"$SDK/source" -L$O $O/linker.cmd \
  -Wl,-m,$O/nanopb.map -Wl,--rom_model -Wl,--warn_sections -L"$TC/lib" -llibc.a -o $O/nanopb.out
"$TC/bin/tiarmsize" $O/nanopb.out | tee $O/size.txt
