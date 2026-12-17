#!/bin/bash
# Build the TrustZone port for the LP-MSPM33C321A: a secure image (key, HMAC-SHA256, NSC entry functions, SecureFault recovery)
# and a non-secure application that checks it and prints on the serial port. TI's SDK files (startup, linker command file,
# partition.h, config.h, sns_helpers.h) are copied from the TI example security/memory_protect at build time, not stored here.
# BUILD ONLY: never touches a probe or a board.   ports/trustzone-mspm33/build.sh  -> $OUT/secure.out, ns.out, size.txt (OUT default ./out-tz)
# Env: SYSCONFIG_DIR (SysConfig 1.28.x folder), SEC_STACK (default 2048), NS_STACK (default 4096).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; for d in "${SYSCONFIG_DIR:-}" /Applications/ti/sysconfig_1.28.0 /Volumes/Seagate/ti/sysconfig_1.28.0; do [ -x "$d/sysconfig_cli.sh" ] && SYSCFG_TOOL="$d/sysconfig_cli.sh" && break; done
[ -n "$SYSCFG_TOOL" ] || { echo "SysConfig 1.28.x not found: set SYSCONFIG_DIR" >&2; exit 2; }
SEC_STACK="${SEC_STACK:-2048}"; NS_STACK="${NS_STACK:-4096}"
EX="$SDK/examples/nortos/LP_MSPM33C321A/security/memory_protect"
OUT="${OUT:-$PWD/out-tz}"; rm -rf "$OUT"; mkdir -p "$OUT/s" "$OUT/n" "$OUT/gen_s" "$OUT/gen_n"
cp "$EX/memory_protect_secure/"{config.h,partition.h,sns_helpers.h} "$OUT/s/"
cp "$EX/memory_protect_secure/ticlang/startup_mspm33c321x_ticlang_s.c" "$OUT/s/"
sed -E "s/^--stack_size=[0-9]+/--stack_size=$SEC_STACK/" "$EX/memory_protect_secure/ticlang/mspm33c321a_s.cmd" > "$OUT/s/link_s.cmd"
cp "$EX/memory_protect_nonsecure/ticlang/startup_mspm33c321x_ticlang_ns.c" "$OUT/n/"
sed -E "s/^--stack_size=[0-9]+/--stack_size=$NS_STACK/" "$EX/memory_protect_nonsecure/ticlang/mspm33c321a_ns.cmd" > "$OUT/n/link_n.cmd"
grep -q "stack_size=$SEC_STACK" "$OUT/s/link_s.cmd" && grep -q "stack_size=$NS_STACK" "$OUT/n/link_n.cmd" || { echo "stack size line not found in TI's linker files"; exit 1; }
python3 "$HERE/host/keygen.py" "$OUT" || exit 1
for w in s n; do
  cp "$HERE/src/$([ $w = s ] && echo secure || echo ns).syscfg" "$OUT/gen_$w/$w.syscfg"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$OUT/gen_$w" "$OUT/gen_$w/$w.syscfg" > "$OUT/gen_$w/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED ($w)"; tail -8 "$OUT/gen_$w/sysconfig.log"; exit 1; }
done
ARCH="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16"
INC="-I$SDK/source -I$SDK/source/third_party/CMSIS/Core/Include"
DEFS="-D__MSPM33C321A__ -D__ARM_ARCH=8 -DSEC_STACK=$SEC_STACK -DNS_STACK=$NS_STACK"
cd "$OUT"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
SF=($ARCH $DEFS -D__SAUREGION_PRESENT=1 -mcmse -Os -gdwarf-3 -Wall $INC -Is -Igen_s -I"$HERE/src")
cc1 "${SF[@]}" -c "$HERE/src/secure_main.c" -o s/secure_main.o
cc1 "${SF[@]}" -c "$HERE/src/sha256.c" -o s/sha256.o
cc1 "${SF[@]}" -c "$OUT/key.c" -o s/key.o
cc1 "${SF[@]}" -c s/startup_mspm33c321x_ticlang_s.c -o s/startup.o
cc1 "${SF[@]}" -c gen_s/ti_msp_dl_config.c -o s/dlcfg.o
NF=($ARCH $DEFS -Os -gdwarf-3 -Wall $INC -In -Igen_n -I"$HERE/src" -I"$OUT")
cc1 "${NF[@]}" -c "$HERE/src/ns_main.c" -o n/ns_main.o
cc1 "${NF[@]}" -c n/startup_mspm33c321x_ticlang_ns.c -o n/startup.o
cc1 "${NF[@]}" -c gen_n/ti_msp_dl_config.c -o n/dlcfg.o
LIBDL="$SDK/source/ti/driverlib/lib/ticlang/m33/mspm33c321x/driverlib.a"
if [ $ok = 1 ]; then
  "$CLANG" $ARCH -Wl,-u,_c_int00 s/*.o "-Wl,--import_cmse_lib_out=implib.o" "-l$LIBDL" "-L$SDK/source" s/link_s.cmd -Wl,-m,secure.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o secure.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 1 ]; then
  "$CLANG" $ARCH -Wl,-u,_c_int00 n/*.o "-l$OUT/implib.o" "-l$LIBDL" "-L$SDK/source" n/link_n.cmd -Wl,-m,ns.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o ns.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
for m in secure.map ns.map; do grep -E '^ +(BCR|BSL)_CONFIG ' $m | awk '$4!="00000000"{print "NONMAIN USED in '$m'"; bad=1} END{exit bad}' || exit 1; done
# the key must not be in the non-secure image
python3 "$HERE/host/keygen.py" --check-ns "$OUT" ns.out || exit 1
sz() { python3 -c "import re,sys;m=open(sys.argv[2]).read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1" "$2"; }
read SFL SFU <<< "$(sz FLASH secure.map)"; read SNS SNU <<< "$(sz NSC_FLASH secure.map)"; read SRL SRU <<< "$(sz SRAM secure.map)"
read NFL NFU <<< "$(sz FLASH ns.map)"; read NRL NRU <<< "$(sz SRAM ns.map)"
echo "mspm33c321a trustzone secure_flash_used=$SFU secure_flash_len=$SFL nsc_used=$SNU nsc_len=$SNS secure_ram_used=$SRU secure_ram_len=$SRL ns_flash_used=$NFU ns_flash_len=$NFL ns_ram_used=$NRU ns_ram_len=$NRL sec_stack=$SEC_STACK ns_stack=$NS_STACK" | tee size.txt
echo "built $OUT/secure.out and $OUT/ns.out"
