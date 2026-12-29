#!/bin/bash
# wolfCrypt (wolfSSL v5.9.4-stable) on the LP-MSPM33C321A with TI Arm Clang and the MSPM33 SDK DriverLib: wolfcrypt_test and benchmark_test, one plain image.
# BUILD ONLY: never touches a probe or a board.
#   bash build.sh              -> out/<name>/wolf.out, wolf.map, build.log, size.txt   (name = c-32, c-160, asm-32 ...)
# Env: SOAK (seconds of 5 s clock stamps after the tests, default 0; 330 gives the host a span over 300 s for the clock fit), ARM (0 default, or 1: wolfSSL's Thumb-2 assembly for AES, SHA, ChaCha, Curve25519; use with SP=asm), MHZ (32 default, or 160), SP (c default, or asm: the SP code for ARM Cortex-M in assembly), OPT (default -O2), STACK (default 24576), HEAP (default 49152),
#      SYSCONFIG_DIR (SysConfig 1.28.x folder), OUTDIR (default out/<SP>-<MHZ>).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; 
# wolfSSL: WOLFSSL_DIR if set, else third-party/wolfssl/, else its upstream/ folder that third-party/wolfssl/fetch.sh fills.
W="${WOLFSSL_DIR:-$REPO/third-party/wolfssl}"; [ -d "$W/wolfcrypt" ] || W="$W/upstream"
[ -d "$W/wolfcrypt" ] || { echo "wolfSSL source not found: run third-party/wolfssl/fetch.sh" >&2; exit 2; }
MHZ="${MHZ:-32}"; SP="${SP:-c}"; OPT="${OPT:--O2}"; STACK="${STACK:-24576}"; HEAP="${HEAP:-49152}"; EXTRA="${EXTRA:-}"
TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"   # SDK (MSPM33) and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; for d in "${SYSCONFIG_DIR:-}"; do [ -x "$d/sysconfig_cli.sh" ] && SYSCFG_TOOL="$d/sysconfig_cli.sh" && break; done
[ -n "$SYSCFG_TOOL" ] || { echo "SysConfig 1.28.x not found: set SYSCONFIG_DIR" >&2; exit 2; }
ARM="${ARM:-0}"; B="${OUTDIR:-$HERE/out/$SP-$MHZ$([ "$ARM" = 1 ] && echo -armasm)}"; G="$B/gen"; rm -rf "$B"; mkdir -p "$B/o" "$G"
cp "$HERE/board/wolfssl$MHZ.syscfg" "$G/"
"$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/wolfssl$MHZ.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
SOAK="${SOAK:-0}"; DEFS=(-DFRL_HEAP_BYTES=$HEAP -DFRL_STACK_BYTES=$STACK -DWOLFSSL_USER_SETTINGS -DFRL_CPU_HZ=${MHZ}000000u)
[ "$SOAK" != 0 ] && DEFS+=(-DFRL_SOAK_S=$SOAK)
[ "$SP" = asm ] && DEFS+=(-DFRL_SP_ASM)
ARM="${ARM:-0}"; [ "$ARM" = 1 ] && DEFS+=(-DFRL_ARMASM)
COMMON=(-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 "@$G/device.opt" -I"$G" -I"$HERE/board" -I"$W" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -std=gnu11 -ffunction-sections -fdata-sections -w "${DEFS[@]}" $EXTRA)
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -Os "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -Os "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c" -o o/startup.o
cc1 "$OPT" "${COMMON[@]}" -c "$HERE/board/main.c" -o o/main.o
SKIP=" sp_cortexm sp_c32 selftest wolfcrypt_first wolfcrypt_last "
[ "$SP" = asm ] && SKIP=" sp_c32 selftest wolfcrypt_first wolfcrypt_last " || SKIP=" sp_cortexm selftest wolfcrypt_first wolfcrypt_last "
for f in "$W"/wolfcrypt/src/*.c "$W/wolfcrypt/test/test.c" "$W/wolfcrypt/benchmark/benchmark.c"; do
  n="$(basename "${f%.c}")"; case "$SKIP" in *" $n "*) continue;; esac
  cc1 "$OPT" "${COMMON[@]}" -c "$f" -o "o/$n.o"
done
if [ "$ARM" = 1 ]; then for f in "$W"/wolfcrypt/src/port/arm/thumb2-*_c.c; do cc1 "$OPT" "${COMMON[@]}" -c "$f" -o "o/$(basename "${f%.c}").o"; done; fi
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > linker.cmd
if [ $ok = 1 ]; then
  "$CLANG" -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,--heap_size=$HEAP -Wl,-m,wolf.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o wolf.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' wolf.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
sz() { python3 -c "import re,sys;m=open('wolf.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
read RAMLEN RAMUSED <<< "$(sz SRAM)"; read FLLEN FLUSED <<< "$(sz FLASH)"
echo "mspm33c321a wolfssl arm=$ARM sp=$SP mhz=$MHZ opt=$OPT flash_used=$FLUSED flash_len=$FLLEN ram_used=$RAMUSED ram_len=$RAMLEN stack_bytes=$STACK heap_bytes=$HEAP" | tee size.txt
"$CC/bin/tiarmsize" wolf.out | tee -a size.txt
echo "built $B/wolf.out"
