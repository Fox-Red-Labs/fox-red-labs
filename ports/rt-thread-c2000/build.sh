#!/bin/bash
# Build RT-Thread v5.3.0 for the LAUNCHXL-F2800137 (C28x, 120 MHz, 36 kB RAM) with cl2000 25.11.1.LTS and C2000Ware 26.02. BUILD ONLY: never touches a probe.
#   ports/rt-thread-c2000/build.sh   -> $OUT/rtt.out, rtt.map, build.log (OUT default ./out-rtt)
# Env: LCMD (link file; board/f2800137_rtt_ramsw.cmd runs the switch path from RAM), CLOCK (xtal, default: 20 MHz crystal Y2 as the PLL source; intosc: the internal 10 MHz oscillator), OPT (default 2), EXTRA (extra cl2000 flags)
set -u
CLOCK="${CLOCK:-xtal}"; [ "$CLOCK" = xtal ] && CLKDEF="--define=USE_PLL_SRC_XTAL" || CLKDEF=""
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; RT="$REPO/third-party/rt-thread"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }   # FRL_C2000WARE and FRL_C2000_CGT override
C2K="$(tp c2000ware --path)" || exit 2
CGT="$(tp c2000_cgt --path)" || exit 2
OUT="${OUT:-$PWD/out-rtt}"; rm -rf "$OUT/o"; mkdir -p "$OUT/o"; cd "$OUT"
CF="-v28 -ml -mt --float_support=fpu32 --abi=eabi --opt_level=${OPT:-2} --opt_for_speed=${SPEED:-1} --c99 --gen_func_subsections=on --define=CPU1 --define=_FLASH --diag_suppress=10063 --diag_wrap=off -I$CGT/include $CLKDEF ${EXTRA:-}"
RTDEF="--define=__RT_KERNEL_SOURCE__ --define=__RT_IPC_SOURCE__"
INC="$RTDEF -I$HERE/board/sys -I$HERE/board -I$RT/include -I$RT/libcpu/ti-dsp/c28x -I$RT/components/finsh -I$RT/components/drivers/include -I$RT/components/drivers/include/drivers -I$RT/components/drivers/include/ipc -I$RT/components/drivers/include/core"
CW="--define=_LAUNCHXL_F2800137 --define=F280013x=1 -I$C2K -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib"
: > build.log; ok=1
cc() { local o="$1"; shift; echo "cl2000 $*" >> build.log; "$CGT/bin/cl2000" $CF "$@" --output_file=o/$o.obj >> build.log 2>&1 || { ok=0; echo "FAILED: $o" >> build.log; }; }
KSRC="clock components idle ipc irq kservice mem mempool object scheduler_comm scheduler_up thread timer cpu_up defunct"
for f in $KSRC; do [ -f "$RT/src/$f.c" ] && cc k_$f $INC -c "$RT/src/$f.c"; done
for f in kerrno kstdio kstring rt_vsnprintf_std; do cc kl_$f $INC -c "$RT/src/klibc/$f.c"; done
cc device $INC -c "$RT/components/drivers/core/device.c"
for f in shell msh cmd msh_parse; do cc sh_$f $INC -c "$RT/components/finsh/$f.c"; done
cc cpuport $INC -c "$RT/libcpu/ti-dsp/c28x/cpuport.c"
cc context $INC -c "$RT/libcpu/ti-dsp/c28x/context.s"
cc board $INC -c "$HERE/board/board.c"
cc hw $CW -I"$HERE/board" -c "$HERE/board/hw.c"
cc app $INC -c "$HERE/board/app.c"
cc device_c $CW -c "$C2K/device_support/f280013x/common/source/device.c"
cc codestart $CW -c "$C2K/device_support/f280013x/common/source/f280013x_codestartbranch.asm"
if [ $ok = 1 ]; then "$CGT/bin/cl2000" $CF -z --entry_point code_start --stack_size=${STACKWORDS:-0x200} --heap_size=0 -i"$CGT/lib" -i"$C2K" --reread_libs --rom_model \
  -m rtt.map -o rtt.out o/*.obj "${LCMD:-$HERE/board/f2800137_rtt.cmd}" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a >> build.log 2>&1 || ok=0; fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -E "error|FAILED|undefined|overflow|cannot|unresolved" build.log | head -${SHOW:-25}; exit 1; fi
echo "built $OUT/rtt.out"
