#!/bin/bash
# bash host/size_other.sh g3519|l2228  - BUILD ONLY (no probe, no board): link the bytecode image for another MSPM0 device to read its size.
# The device's clock and peripheral setup come from SysConfig on the SDK's own "empty" example; board/main.c's names for the LED and UART
# (GPIO_LED_*, UART_0_INST) are mapped to PA0 and UART0 by a shim header, so the pin choice is not checked. Needs out-bc/bc_tests.c from a BC=1 build.
set -e
cd "$(dirname "$0")/.."
B=$1
REPO="$(cd "$(dirname "$0")/../../.." && pwd)"; TOOLPATH="$REPO/tools/frl/toolpath.py"
SDK=${SDK:-$(python3 "$TOOLPATH" mspm0_sdk --path)} || exit 2
TC=${TC:-$(python3 "$TOOLPATH" ticlang --path --version 5.1.1.LTS)} || exit 2
SYSCFG=${SYSCFG:-$(python3 "$TOOLPATH" sysconfig --version 1.28.0)} || exit 2
case $B in g3519) EX=LP_MSPM0G3519; ST=startup_mspm0g351x_ticlang.c;; l2228) EX=LP_MSPM0L2228; ST=startup_mspm0l222x_ticlang.c;; *) echo "g3519 or l2228"; exit 2;; esac
O=out-$B; rm -rf $O; mkdir -p $O
E=$SDK/examples/nortos/$EX/driverlib/empty
$SYSCFG --compiler ticlang --product "$SDK/.metadata/product.json" --output $O $E/empty.syscfg > $O/sysconfig.log 2>&1
cat > $O/shim_dl.h <<'EOS'
#include "ti_msp_dl_config.h"
#ifndef GPIO_LED_PORT
#define GPIO_LED_PORT GPIOA
#define GPIO_LED_PIN_PIN DL_GPIO_PIN_0
#define GPIO_LED_PIN_IOMUX IOMUX_PINCM1
#endif
#ifndef UART_0_INST
#define UART_0_INST UART0
#endif
EOS
sed 's|#include "ti_msp_dl_config.h"|#include "shim_dl.h"|' board/main.c > $O/main_shim.c
sed -E "s/^--stack_size=[0-9]+/--stack_size=${STACK:-1536}\n--heap_size=0/" $O/device_linker.cmd > $O/linker.cmd
TP=../../third-party/pikapython; API=$TP/api/pikascript-api; CC=$TC/bin/tiarmclang
CF="-Os -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -ffunction-sections -fdata-sections @$O/device.opt -DPIKA_CONFIG_ENABLE -DPIKA_BYTECODE_ONLY_ENABLE=1 -DHEAP_BYTES=${HEAP:-2136} -DPIKA_ARG_NUM_MAX=6 -DSTACK_BYTES=${STACK:-1536} -Iboard -I$O -I$API -I$TP/src -I$TP/lib/PikaStdLib -Iboard/stub -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -w"
SRCS="$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$ST $O/main_shim.c board/libc_min.c board/bc_stub.c board/heap_bm.c $O/ti_msp_dl_config.c out-bc/bc_tests.c $API/__pikaBinding.c"
for f in $TP/src/*.c; do case $f in */PikaParser.c) continue;; esac; SRCS="$SRCS $f"; done
for f in $TP/lib/PikaStdLib/*.c; do h=$(basename ${f%.c}); [ "$h" = PikaDebuger_Debuger ] && h=PikaDebug_Debuger; [ -f "$API/$h.h" ] && SRCS="$SRCS $f"; done
SRCS="$SRCS $(ls $API/*.c | grep -v -e __pikaBinding -e pikaScript.c -e __asset -e bc_tests || true)"
for f in $SRCS; do X=""; [ "$(basename $f)" = PikaPlatform.c ] && X="-include board/nostdout.h"; $CC $CF $X -c $f -o $O/$(basename ${f%.c}).obj; done
$CC -Wl,-u,_c_int00 $O/*.obj -Wl,--unused_section_elimination=on -ldevice.cmd.genlibs -L"$SDK/source" -L$O $O/linker.cmd -Wl,-m,$O/pika.map -Wl,--rom_model -L"$TC/lib" -llibc.a -o $O/pika.out 2>&1 | head
"$TC/bin/tiarmsize" $O/pika.out | tee $O/size.txt
