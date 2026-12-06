#!/bin/bash
# Build mruby/c 4.0.0 for the LP-MSPM0L2228 (Cortex-M0+, 32 MHz, 256 kB flash, 32 kB RAM) with TI Arm Clang and the MSPM0 SDK DriverLib, no RTOS.
# BUILD ONLY: never touches a probe or a board.
#   ports/mrubyc/build.sh          -> $OUT/mrubyc.out, mrubyc.map, build.log, size.txt        (OUT default ./out-mrubyc)
#   ports/mrubyc/build.sh mrbc     -> mruby's bytecode compiler, built from mruby's source with the Mac's own Ruby and compiler
#   ports/mrubyc/build.sh mac      -> $OUT/mrubyc-ref: the same VM (same config) on the POSIX HAL for the Mac, running .mrb files
# Env: OPT (default -Os), POOL (bytes of VM pool; default: all RAM left after the stack, static data and the program buffer),
#      STACK (C stack, default 4096), PROG (bytes of RAM buffer for host-loaded bytecode, default 4096),
#      INT64=1 (64-bit Integer), FLOAT=0|1|2 (default 2: double), MATH=0|1 (default 1), PROF=1 (memory profiling, slow),
#      NDEBUG=0 (keep upstream's debug marks), MRBC (path of mrbc), SCRATCH (default ports/mrubyc/scratch, untracked), SYSCONFIG_DIR.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; UP="$REPO/third-party/mrubyc"
SCRATCH="${SCRATCH:-$HERE/scratch}"; mkdir -p "$SCRATCH"
MRBC="${MRBC:-$SCRATCH/mruby-build/host/bin/mrbc}"
OUT="${OUT:-$PWD/out-mrubyc}"; mkdir -p "$OUT"
INT64="${INT64:-0}"; FLOAT="${FLOAT:-2}"; MATH="${MATH:-1}"; PROF="${PROF:-0}"; NDEBUG="${NDEBUG:-1}"
CFG=(-DMRBC_USE_FLOAT=$FLOAT -DMRBC_USE_MATH=$MATH)
[ "$INT64" = 1 ] && CFG+=(-DMRBC_INT64)
[ "$PROF" = 1 ] && CFG+=(-DMRBC_USE_ALLOC_PROF)
[ "$NDEBUG" = 1 ] && CFG+=(-DNDEBUG)
SRCS="alloc c_array c_hash c_math c_numeric c_object c_proc c_range c_string class console error global keyvalue load mrblib rrt0 symbol value vm"
if [ "${1:-}" = mrbc ]; then
  # mruby 4.0.0 (tag 4.0.0, commit 831da26b): only mrbc is built; needs the Mac's /usr/bin/ruby (2.6.10) and clang, nothing installed.
  MSRC="${MRUBY_SRC:-$SCRATCH/mruby-src}"
  [ -d "$MSRC" ] || git clone -q --depth 1 --branch 4.0.0 https://github.com/mruby/mruby.git "$MSRC" || exit 1
  printf "MRuby::Build.new do |conf|\n  conf.toolchain :clang\n  conf.gem core: 'mruby-bin-mrbc'\nend\n" > "$SCRATCH/mrbc-config.rb"
  ( cd "$MSRC" && MRUBY_CONFIG="$SCRATCH/mrbc-config.rb" MRUBY_BUILD_DIR="$SCRATCH/mruby-build" ruby ./minirake -j8 > "$SCRATCH/mruby-build.log" 2>&1 ) || { echo "MRBC BUILD FAILED"; tail -15 "$SCRATCH/mruby-build.log"; exit 1; }
  echo "built $SCRATCH/mruby-build/host/bin/mrbc"; exit 0
fi
[ -x "$MRBC" ] || { echo "mrbc not found: run ports/mrubyc/build.sh mrbc" >&2; exit 2; }
if [ "${1:-}" = mac ]; then
  M="$OUT/mac"; rm -rf "$M"; mkdir -p "$M"
  for s in $SRCS; do clang -O2 -w "${CFG[@]}" -DMRBC_REQUIRE_64BIT_ALIGNMENT -I"$UP/hal/posix" -I"$UP/src" -c "$UP/src/$s.c" -o "$M/$s.o" || exit 1; done
  clang -O2 -w "${CFG[@]}" -I"$UP/hal/posix" -I"$UP/src" -c "$UP/hal/posix/hal.c" -o "$M/hal.o" || exit 1
  clang -O2 -w "${CFG[@]}" -I"$UP/hal/posix" -I"$UP/src" -c "$HERE/host/ref_main.c" -o "$M/ref_main.o" || exit 1
  clang "$M"/*.o -lm -o "$OUT/mrubyc-ref" || exit 1
  echo "built $OUT/mrubyc-ref (mruby/c 4.0.0 POSIX HAL, same config)"; exit 0
fi
OPT="${OPT:--Os}"; STACK="${STACK:-4096}"; PROG="${PROG:-4096}"
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; [ -n "${SYSCONFIG_DIR:-}" ] && SYSCFG_TOOL="$SYSCONFIG_DIR/sysconfig_cli.sh"
[ -x "$SYSCFG_TOOL" ] || SYSCFG_TOOL="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2   # FRL_SYSCONFIG or SYSCONFIG_DIR overrides
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
B="$OUT"; G="$OUT/gen"; W="$OUT/work"; rm -rf "$B/o" "$W"; mkdir -p "$B/o" "$G" "$W"
if [ ! -f "$G/ti_msp_dl_config.c" ] || ! cmp -s "$HERE/board/mrubyc.syscfg" "$G/mrubyc.syscfg"; then
  rm -rf "$G"; mkdir -p "$G"; cp "$HERE/board/mrubyc.syscfg" "$G/"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/board/mrubyc.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
fi
# built-in programs: ruby/builtin/*.rb -> bytecode arrays in flash (mrbc without local-variable names, as upstream's own mrblib)
mkdir -p "$W/gen"; : > "$W/gen/progs.c"; names=()
for f in "$HERE"/ruby/builtin/*.rb; do n=$(basename "$f" .rb); names+=("$n"); "$MRBC" --remove-lv -Bprog_$n -o "$W/gen/$n.c" "$f" || exit 1; cat "$W/gen/$n.c" >> "$W/gen/progs.c"; done
{ echo "#include <stdint.h>"; echo "struct frl_prog { const char *name; const uint8_t *code; };"; echo "#define PROGS_COUNT ${#names[@]}"; echo "extern const struct frl_prog progs[];"; } > "$W/gen/progs.h"
{ echo '#include "progs.h"'; for n in "${names[@]}"; do echo "extern const uint8_t prog_$n[];"; done; echo "const struct frl_prog progs[] = {"; for n in "${names[@]}"; do echo "  { \"$n\", prog_$n },"; done; echo "};"; } > "$W/gen/progs_tbl.c"
COMMON=(-mthumb $ARCH "@$G/device.opt" -I"$G" -I"$HERE/board" -I"$W/gen" -I"$UP/src" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -w -std=gnu11 -ffunction-sections -fdata-sections
        -DMRBC_REQUIRE_32BIT_ALIGNMENT -DZB_STACK_BYTES="$STACK" -DPROG_BYTES="$PROG" "${CFG[@]}")
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l222x_ticlang.c" -o o/startup.o
for f in "$HERE"/board/*.c "$W/gen/progs.c" "$W/gen/progs_tbl.c"; do n=$(basename "$f" .c)
  extra=(); [ "$n" = main ] && extra=(-DPOOL_BYTES="${POOL:-1024}")
  cc1 "$OPT" "${COMMON[@]}" ${extra[@]+"${extra[@]}"} -c "$f" -o "o/$n.o"
done
for s in $SRCS; do cc1 "$OPT" "${COMMON[@]}" -c "$UP/src/$s.c" -o "o/$s.o"; done
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > linker.cmd
link() { "$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -Wl,--heap_size=0 -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,mrubyc.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o mrubyc.out >> build.log 2>&1; }
sz() { python3 -c "import re,sys;m=open('mrubyc.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
if [ $ok = 1 ] && [ -z "${POOL:-}" ]; then
  # pass 1 with a 1 kB pool tells how much RAM the rest takes; the pool is then everything that is left (multiple of 8)
  link || ok=0
  if [ $ok = 1 ]; then read RAMLEN RAMUSED <<< "$(sz SRAM)"; POOL=$(( (RAMLEN - (RAMUSED - 1024)) / 8 * 8 - 16 ))
    cc1 "$OPT" "${COMMON[@]}" -DPOOL_BYTES="$POOL" -c "$HERE/board/main.c" -o o/main.o; fi
fi
[ $ok = 1 ] && { link || ok=0; }
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' mrubyc.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
read RAMLEN RAMUSED <<< "$(sz SRAM)"; read FLLEN FLUSED <<< "$(sz FLASH)"
echo "mspm0l2228 mrubyc opt=$OPT int64=$INT64 float=$FLOAT math=$MATH ndebug=$NDEBUG prof=$PROF flash_used=$FLUSED flash_len=$FLLEN ram_used=$RAMUSED ram_len=$RAMLEN pool_bytes=$POOL stack_bytes=$STACK prog_buf_bytes=$PROG static_ram=$((RAMUSED-POOL-STACK-PROG))" | tee size.txt
echo "built $B/mrubyc.out"
