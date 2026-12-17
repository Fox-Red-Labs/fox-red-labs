#!/bin/bash
# MCUboot (the MSPM33 SDK's copy of bootutil) as a plain first image on the LP-MSPM33C321A, plus two signed test application images.
# BUILD ONLY: never touches a probe or a board.   bash build.sh   -> out/bl-sw, out/bl-hw (bootloaders), out/img (signed images), logs/size.txt
# Env: SYSCONFIG_DIR (SysConfig 1.28.x folder), IMGTOOL_PY (python with click, cryptography, cbor, intelhex; default python3), FILLER (app filler bytes, default 49152).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"
CLANG="$CC/bin/tiarmclang"; MB="$SDK/source/third_party/mcuboot"
SYSCFG_TOOL=""; for d in "${SYSCONFIG_DIR:-}" /Applications/ti/sysconfig_1.28.0; do [ -x "$d/sysconfig_cli.sh" ] && SYSCFG_TOOL="$d/sysconfig_cli.sh" && break; done
[ -n "$SYSCFG_TOOL" ] || { echo "SysConfig 1.28.x not found: set SYSCONFIG_DIR" >&2; exit 2; }
PY="${IMGTOOL_PY:-python3}"; FILLER="${FILLER:-49152}"
O="$HERE/out"; G="$O/gen"; mkdir -p "$O" "$G" "$HERE/logs"
# imgtool: the SDK's copy, unchanged
rm -rf "$O/imgtool-tool"; mkdir -p "$O/imgtool-tool"; cp -R "$MB/scripts/imgtool" "$MB/scripts/imgtool.py" "$O/imgtool-tool/"
IMGTOOL="$PY $O/imgtool-tool/imgtool.py"; export IMGTOOL
bash "$HERE/host/keys.sh" >/dev/null || exit 1
# SysConfig output (clock, UART, LEDs, SHAW, DMA)
cp "$HERE/board/mcuboot.syscfg" "$G/"
"$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/board/mcuboot.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
# the trusted public key (test key A) as C
$IMGTOOL getpub -k "$O/keys/TEST-KEY-A.pem" -l c 2>/dev/null | grep -v -E '^(Warning|To enable)' > "$G/pub_key.inc"
{ echo '#include <bootutil/sign_key.h>'; cat "$G/pub_key.inc"
  echo 'const struct bootutil_key bootutil_keys[] = { { .key = ecdsa_pub_key, .len = &ecdsa_pub_key_len } };'
  echo 'const int bootutil_key_cnt = 1;'; } > "$G/boot_keys.c"
ARCH="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16"
INC=(-I"$HERE/board" -I"$HERE/board/mcuboot_config/.." -I"$G" -I"$MB/boot/bootutil/include" -I"$MB/ext/mbedtls-asn1/include" -I"$MB/ext" "-I$SDK/source/ti/boot_manager/ecc/include" "-I$SDK/source/ti/boot_manager/sha2sw/inc" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" "-I$SDK/examples/nortos/LP_MSPM33C321A/boot_manager/customer_secure_code")
mklink() { sed -E -e "s/^--stack_size=[0-9]+/--stack_size=$3/" -e "s/(FLASH +\(RX\) +: origin = )0x[0-9A-Fa-f]+, length = 0x[0-9A-Fa-f]+/\1$1, length = $2/" -e "s/\.intvecs: +palign\(16\) \{\} > 0x10000000/.intvecs: palign(16) {} > $1/" "$G/device_linker.cmd"; }
SRCS=(boot_record bootutil_misc bootutil_public caps encrypted fault_injection_hardening fault_injection_hardening_delay_rng_mbedtls image_ec image_ec256 image_ed25519 image_mldsa87 image_rsa image_validate loader swap_misc swap_move swap_scratch tlv)
build_bl() {   # $1 = sw|hw
  local V=$1 B="$O/bl-$1" F=(); mkdir -p "$B/o"; : > "$B/build.log"; local ok=1
  [ $V = hw ] && F=(-DBL_HW_SHA)
  cc1() { echo "$CLANG $*" >> "$B/build.log"; "$CLANG" "$@" >> "$B/build.log" 2>&1 || ok=0; }
  local C=($ARCH "@$G/device.opt" "${INC[@]}" -D__MSPM33C321A__ "-DBL_HASH_NAME=\"$V\"" ${F[@]+"${F[@]}"} -Os -ffunction-sections -fdata-sections -gdwarf-3 -w)
  mkdir -p "$B/src"
  cp "$MB/boot/bootutil/src/"*.c "$MB/boot/bootutil/src/"*.h "$B/src/"
  # one change to the SDK's image_validate.c: clear the DMA and digest flags before each hash (the SDK clears them only in the key-hash loop)
  python3 - "$B/src/image_validate.c" <<'PY' || exit 1
import sys
p=sys.argv[1]; t=open(p).read()
k="        /* Initialize SHA hardware */\n"
assert t.count(k)==1
t=t.replace(k,k+"        dmaDone = false;\n        digestReady = false;\n")
open(p,"w").write(t)
PY
  # one change to the SDK's msp_crypto.c: copy key, hash and signature into 4-byte-aligned buffers before the ECDSA call
  cp "$MB/ext/msp-crypto/msp_crypto.c" "$B/src/msp_crypto.c"
  [ "${ALIGN_COPY:-1}" = 1 ] && python3 - "$B/src/msp_crypto.c" <<'PY' || [ "${ALIGN_COPY:-1}" = 0 ] || exit 1
import sys
p=sys.argv[1]; t=open(p).read()
k="    ret = Crypto_ECDSA_P256_verify(\n        pk,              /* pk_x: first 32 bytes */\n        pk + KEYLEN,     /* pk_y: next 32 bytes */\n        hash,            /* message digest */\n        sig,             /* sig_r: first 32 bytes */\n        sig + KEYLEN     /* sig_s: next 32 bytes */\n    );"
assert t.count(k)==1
t=t.replace(k,"    static uint32_t a_pk[16], a_h[8], a_sig[16];\n    memcpy(a_pk, pk, 64); memcpy(a_h, hash, 32); memcpy(a_sig, sig, 64);\n    ret = Crypto_ECDSA_P256_verify((uint8_t *)a_pk, (uint8_t *)a_pk + KEYLEN, (uint8_t *)a_h, (uint8_t *)a_sig, (uint8_t *)a_sig + KEYLEN);")
open(p,"w").write(t)
PY
  for s in "${SRCS[@]}"; do cc1 "${C[@]}" -I"$MB/boot/bootutil/src" -c "$B/src/$s.c" -o "$B/o/$s.o"; done
  for f in "$MB/ext/mbedtls-asn1/src/asn1parse.c" "$MB/ext/mbedtls-asn1/src/platform_util.c" "$B/src/msp_crypto.c" "$HERE/board/flash_map_backend.c" "$HERE/board/bl_main.c" "$G/boot_keys.c" "$G/ti_msp_dl_config.c"; do
    cc1 "${C[@]}" -c "$f" -o "$B/o/$(basename "${f%.c}").o"; done
  cc1 "${C[@]}" -c "$SDK/source/ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c" -o "$B/o/startup.o"
  mklink 0x10000000 0x0000F000 1024 > "$B/linker.cmd"
  if [ $ok = 1 ]; then
    "$CLANG" $ARCH -Wl,-u,_c_int00 "$B"/o/*.o -Wl,--unused_section_elimination=on "-l$SDK/source/ti/boot_manager/lib/ticlang/m33/bimsupport.a" "-l$SDK/source/ti/crypto/lib/ticlang/m33/mspm33c321x/cryptolib.a" "-l$SDK/source/ti/driverlib/lib/ticlang/m33/mspm33c321x/driverlib.a" -Wl,--heap_size=256 "-L$SDK/source" "$B/linker.cmd" -Wl,-m,"$B/bl.map" -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o "$B/bl.out" >> "$B/build.log" 2>&1 || ok=0
  fi
  if [ $ok = 0 ]; then echo "BOOTLOADER $V BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" "$B/build.log" | head -20; exit 1; fi
  grep -E '^ +(BCR|BSL)_CONFIG ' "$B/bl.map" | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
  "$CC/bin/tiarmobjcopy" -O binary --only-section=.intvecs --only-section=.text --only-section=.const --only-section=.cinit --only-section=.rodata --only-section=.ARM.exidx --only-section=.init_array --only-section=.TI.ramfunc --only-section=.binit "$B/bl.out" "$B/bl.bin" 2>/dev/null || "$CC/bin/tiarmobjcopy" -O binary "$B/bl.out" "$B/bl.bin"
}
build_app() {   # $1 = version number
  local V=$1 B="$O/app$1"; mkdir -p "$B/o"; : > "$B/build.log"; local ok=1
  cc1() { echo "$CLANG $*" >> "$B/build.log"; "$CLANG" "$@" >> "$B/build.log" 2>&1 || ok=0; }
  local C=($ARCH "@$G/device.opt" -I"$HERE/board" -I"$G" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -D__MSPM33C321A__ -DAPP_VERSION=$V -DFILLER_BYTES=$FILLER -Os -gdwarf-3 -w)
  cc1 "${C[@]}" -c "$HERE/app/app.c" -o "$B/o/app.o"; cc1 "${C[@]}" -c "$G/ti_msp_dl_config.c" -o "$B/o/cfg.o"
  cc1 "${C[@]}" -c "$SDK/source/ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c" -o "$B/o/startup.o"
  mklink 0x10010200 0x0001BE00 2048 > "$B/linker.cmd"
  [ $ok = 1 ] && "$CLANG" $ARCH -Wl,-u,_c_int00 "$B"/o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" "$B/linker.cmd" -Wl,-m,"$B/app.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$B/app.out" >> "$B/build.log" 2>&1 || ok=0
  if [ $ok = 0 ]; then echo "APP $V BUILD FAILED"; grep -iE "error|undefined|overflow" "$B/build.log" | head; exit 1; fi
  "$CC/bin/tiarmobjcopy" -O binary --only-section=.intvecs --only-section=.text --only-section=.const --only-section=.cinit --only-section=.rodata --only-section=.ARM.exidx --only-section=.init_array --only-section=.TI.ramfunc --only-section=.binit "$B/app.out" "$B/app.bin"
}
build_bl sw || exit 1; build_bl hw || exit 1; build_app 1 || exit 1; build_app 2 || exit 1
bash "$HERE/host/sign.sh" || exit 1
echo built
