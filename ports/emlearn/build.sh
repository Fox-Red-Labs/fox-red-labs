#!/bin/bash
# One command: bash build.sh   -> out/emlearn.out (LP-MSPM0L1306). Never touches a probe or a board.
# emlearn's headers come from ../../third-party/emlearn, unedited. gen/rf_model.h and gen/mlp_model.h are made by host/train.py
# (needs a venv with scikit-learn, emlearn, setuptools); they are kept in gen/ so a build does not need Python.
set -e
cd "$(dirname "$0")"
REPO="$(cd ../.. && pwd)"; tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }   # finds the tools the way frl does; FRL_MSPM0_SDK, FRL_TICLANG, FRL_SYSCONFIG or SDK, TC, SYSCFG override
SDK=${SDK:-$(tp mspm0_sdk --version 2.11.00.07 --path)}
TC=${TC:-$(tp ticlang --version 5.1.1.LTS --path)}
SYSCFG=${SYSCFG:-$(tp sysconfig --version 1.28.0)}
EML=../../third-party/emlearn/emlearn
OPT=${OPT:--Os}
OUT=${OUT:-out}   # CFX="-DNO_RF" or "-DNO_MLP" builds one model only (for the size split); OUT=out-nomlp keeps it apart
STACK=${STACK:-1024}
O=$OUT; mkdir -p $O; rm -f $O/*.obj
$SYSCFG --compiler ticlang --product "$SDK/.metadata/product.json" --output $O board/l1306.syscfg >$O/sysconfig.log 2>&1
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" $O/device_linker.cmd > $O/linker.cmd
CC="$TC/bin/tiarmclang"
CF="$OPT -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -gdwarf-3 -ffunction-sections -fdata-sections @$O/device.opt \
 -I$O -Igen -Iboard/${BOARD_DIR:-l1306} -I$EML -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -DSTACK_BYTES=$STACK $CFX"
for f in $SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l130x_ticlang.c board/main.c $O/ti_msp_dl_config.c; do
  $CC $CF -c $f -o $O/$(basename ${f%.c}).obj
done
$CC -Wl,-u,_c_int00 $O/*.obj -Wl,--unused_section_elimination=on -ldevice.cmd.genlibs -L"$SDK/source" -L$O $O/linker.cmd \
  -Wl,-m,$O/emlearn.map -Wl,--rom_model -Wl,--warn_sections -L"$TC/lib" -llibc.a -o $O/emlearn.out 2>&1 | tee $O/link.log | head -20
"$TC/bin/tiarmsize" $O/emlearn.out | tee $O/size.txt
