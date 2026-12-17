#!/bin/bash
# Build the shared FOC math test for the host (cc) or the F2800137 (cl2000, RAM image).
#   build.sh host        -> $OUT/host/test_host
#   build.sh c28x        -> $OUT/c28x/c28x.out   (run with c2000-launchpad/tools/c2krun.js bench, log:LOG:3200)
# The third-party files are copied to a build folder and one patch is applied (LUT_SIZE 4096 -> 512, the tables must fit 16 k words of RAM).
set -e
HERE=$(cd "$(dirname "$0")" && pwd); REPO=$(cd "$HERE/../.." && pwd); MODE=${1:-host}
OUT=${OUT:-${TMPDIR:-/tmp}/foc-c2000-out}; B=$OUT/$MODE; rm -rf "$B"; mkdir -p "$B/lib"
cp -R "$REPO/third-party/stm32-foc/lib/FOC" "$REPO/third-party/stm32-foc/lib/PID" "$REPO/third-party/stm32-foc/lib/PLL" "$REPO/third-party/stm32-foc/lib/SMO" "$REPO/third-party/stm32-foc/lib/Digital_Filter" "$B/lib/"
(cd "$B" && patch -p1 -s < "$HERE/c28x-lut-size.patch") 
LIBS="$B/lib/FOC/FOC_math.c $B/lib/PID/pid_utils.c $B/lib/PLL/pll.c $B/lib/SMO/sliding_mode_observer.c $B/lib/Digital_Filter/lpf.c"
INC="-I$B/lib/FOC -I$B/lib/PID -I$B/lib/PLL -I$B/lib/SMO -I$B/lib/Digital_Filter"
if [ "$MODE" = host ]; then
  cc -O1 -Wall -Wno-unused $INC -o "$B/test_host" $LIBS "$HERE/test_core.c" "$HERE/test_host.c" -lm
  echo "$B/test_host"
else
  CGT=$(python3 "$REPO/tools/frl/toolpath.py" c2000_cgt --path) || exit 2   # or set FRL_C2000_CGT
  CFLAGS="-v28 -ml -mt --float_support=fpu32 --abi=eabi --c11 --opt_level=1 --diag_suppress=10063"
  mkdir -p "$B/src"
  # library files: no driverlib, one preinclude, no source edits
  for f in $LIBS "$HERE/test_core.c"; do "$CGT/bin/cl2000" $CFLAGS --preinclude="$HERE/c28x_preinclude.h" $INC -I"$CGT/include" -c "$f" --output_file="$B/src/$(basename "${f%.*}").obj" 2>&1 | grep -v "advice\|^$\|without a newline" || true; done
  # test main and harness: C2000Ware headers
  cp "$REPO/c2000-launchpad/bench/driver-tests/harness.c" "$REPO/c2000-launchpad/bench/driver-tests/harness.h" "$HERE/test_c28x.c" "$B/src/"
  rm -f "$B/src"/*.obj.tmp
  mkdir -p "$B/main" && cp "$B/src/harness.c" "$B/src/harness.h" "$B/src/test_c28x.c" "$B/main/"
  echo "void foc_core_test(void) { }   /* placeholder so c2kbuild can link; its object is left out of the final link */" > "$B/main/zz_stub.c"
  "$REPO/c2000-launchpad/tools/c2kbuild.sh" "$B/main" RAM 1 >/dev/null || true
  # link the library objects into the same image: rebuild link with the extra objects
  C2K=${C2000WARE:-$(python3 "$REPO/tools/frl/toolpath.py" c2000ware --path)} || exit 2   # or set FRL_C2000WARE
  OUTD="$B/main/build-RAM-O1"
  "$CGT/bin/cl2000" $CFLAGS -z --entry_point code_start --stack_size=0x200 --heap_size=0x100 --define=RAM --define=generic_ram_lnk -i"$CGT/lib" -i"$C2K" --reread_libs --rom_model -m "$B/c28x.map" -o "$B/c28x.out" \
     $(ls "$OUTD"/obj/*.obj | grep -v zz_stub) "$B/src/FOC_math.obj" "$B/src/pid_utils.obj" "$B/src/pll.obj" "$B/src/sliding_mode_observer.obj" "$B/src/lpf.obj" "$B/src/test_core.obj" \
     "$C2K/device_support/f280013x/common/cmd/280013x_generic_ram_lnk.cmd" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a > "$B/link.log" 2>&1 || { tail -25 "$B/link.log"; exit 1; }
  echo "$B/c28x.out"
fi
