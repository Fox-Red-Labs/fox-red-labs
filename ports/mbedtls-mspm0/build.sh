#!/bin/bash
# Build Mbed TLS 3.6.8 (crypto only, trimmed config) for the LP-MSPM0L2228 (Cortex-M0+, 32 MHz, 256 kB flash, 32 kB RAM) with TI Arm Clang and the MSPM0 SDK DriverLib, no RTOS.
# BUILD ONLY: never touches a probe or a board.
#   ports/mbedtls-mspm0/build.sh        -> $OUT/mbedtls.out, mbedtls.map, build.log, size.txt        (OUT default ./out-mbedtls)
# Env: OPT (default -Os), STACK (bytes of C stack, default 6144), HEAP (bytes of Mbed TLS buffer-allocator heap, default 12288),
#      CFG (config header name in board/, default frl_mbedtls_config.h), SYSCONFIG_DIR.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; MT="$REPO/third-party/mbedtls"
OUT="${OUT:-$PWD/out-mbedtls}"; mkdir -p "$OUT"
OPT="${OPT:--Os}"; STACK="${STACK:-6144}"; HEAP="${HEAP:-12288}"; CFG="${CFG:-frl_mbedtls_config.h}"
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; [ -n "${SYSCONFIG_DIR:-}" ] && SYSCFG_TOOL="$SYSCONFIG_DIR/sysconfig_cli.sh"
[ -x "$SYSCFG_TOOL" ] || SYSCFG_TOOL="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
B="$OUT"; G="$OUT/gen"; rm -rf "$B/o"; mkdir -p "$B/o" "$G"
if [ ! -f "$G/ti_msp_dl_config.c" ] || ! cmp -s "$HERE/board/mbedtls.syscfg" "$G/mbedtls.syscfg"; then
  find "$G" -mindepth 1 -delete; cp "$HERE/board/mbedtls.syscfg" "$G/mbedtls.syscfg"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/mbedtls.syscfg" > "$B/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$B/sysconfig.log"; exit 1; }
fi
COMMON=(-mthumb $ARCH "@$G/device.opt" -I"$G" -I"$HERE/board" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -w -std=gnu11 -ffunction-sections -fdata-sections -DZB_STACK_BYTES="$STACK" -DFRL_HEAP="$HEAP")
MTF=(-I"$MT/include" -I"$MT/library" "-DMBEDTLS_CONFIG_FILE=\"$CFG\"")
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l222x_ticlang.c" -o o/startup.o
cc1 -O2 "${COMMON[@]}" -c "$HERE/board/board.c" -o o/board.o
cc1 "$OPT" "${COMMON[@]}" "${MTF[@]}" -c "$HERE/board/frl_io.c" -o o/frl_io.o
cc1 "$OPT" "${COMMON[@]}" "${MTF[@]}" -c "$HERE/board/trng.c" -o o/trng.o
cc1 "$OPT" "${COMMON[@]}" "${MTF[@]}" -c "$HERE/board/main.c" -o o/main.o
for f in aes asn1parse asn1write bignum bignum_core bignum_mod bignum_mod_raw ccm cipher cipher_wrap constant_time ctr_drbg ecdh ecdsa ecp ecp_curves entropy entropy_poll gcm hkdf md memory_buffer_alloc platform platform_util sha256; do
  cc1 "$OPT" "${COMMON[@]}" "${MTF[@]}" -c "$MT/library/$f.c" -o "o/mbedtls_$f.o"
done
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > linker.cmd
[ $ok = 1 ] && "$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -Wl,--heap_size=0 -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,mbedtls.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o mbedtls.out >> build.log 2>&1 || ok=0
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit|will not fit" build.log | head -20; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' mbedtls.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
sz() { python3 -c "import re,sys;m=open('mbedtls.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
read RAMLEN RAMUSED <<< "$(sz SRAM)"; read FLLEN FLUSED <<< "$(sz FLASH)"
echo "mspm0l2228 mbedtls opt=$OPT flash_used=$FLUSED flash_len=$FLLEN ram_used=$RAMUSED ram_len=$RAMLEN heap_bytes=$HEAP stack_bytes=$STACK static_ram=$((RAMUSED-HEAP-STACK))" | tee size.txt
echo "built $B/mbedtls.out"
