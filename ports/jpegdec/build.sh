#!/bin/bash
# Build JPEGDEC (bitbank2/JPEGDEC, unmodified) for the LP-MSPM0L2228 (Cortex-M0+, 32 MHz, 256 kB flash, 32 kB RAM) with TI Arm Clang and the MSPM0 SDK DriverLib, no RTOS.
# BUILD ONLY: never touches a probe or a board.
#   ports/jpegdec/build.sh        -> $OUT/jpegdec.out, jpegdec.map, build.log, size.txt        (OUT default ./out-jpegdec)
# Env: OPT (default -O2), PIXBUF (MAX_BUFFERED_PIXELS, upstream 2048), FILEBUF (JPEG_FILE_BUF_SIZE, upstream 2048), FILEHW (FILE_HIGHWATER, upstream 1536), STACK (bytes of C stack, default 2048), SYSCONFIG_DIR.
# The three size macros are the library's own (src/JPEGDEC.h) and are plain #defines there, so a scratch copy of the header carries the chosen values; third-party/ is not touched.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; JT="$REPO/third-party/jpegdec/src"
OUT="${OUT:-$PWD/out-jpegdec}"; mkdir -p "$OUT"
OPT="${OPT:--O2}"; STACK="${STACK:-2048}"
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; [ -n "${SYSCONFIG_DIR:-}" ] && SYSCFG_TOOL="$SYSCONFIG_DIR/sysconfig_cli.sh"
[ -x "$SYSCFG_TOOL" ] || SYSCFG_TOOL="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2   # FRL_SYSCONFIG or SYSCONFIG_DIR overrides
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
B="$OUT"; G="$OUT/gen"; W="$OUT/work"; rm -rf "$B/o" "$W"; mkdir -p "$B/o" "$G" "$W"
if [ ! -f "$G/ti_msp_dl_config.c" ] || ! cmp -s "$HERE/board/jpegdec.syscfg" "$G/jpegdec.syscfg"; then
  find "$G" -mindepth 1 -delete; cp "$HERE/board/jpegdec.syscfg" "$G/jpegdec.syscfg"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/jpegdec.syscfg" > "$B/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$B/sysconfig.log"; exit 1; }
fi
python3 "$HERE/host/gen_images_h.py" "$W/jd_images.h"
# Size macros: the library defines MAX_BUFFERED_PIXELS and JPEG_FILE_BUF_SIZE with a plain #define, so a -D would clash; a scratch copy of the header carries the chosen values.
cp "$JT"/JPEGDEC.h "$JT"/JPEGDEC.cpp "$JT"/jpeg.inl "$W/"
[ -n "${PIXBUF:-}" ]  && sed -i '' "s/^#define MAX_BUFFERED_PIXELS .*/#define MAX_BUFFERED_PIXELS $PIXBUF/" "$W/JPEGDEC.h"
[ -n "${FILEBUF:-}" ] && sed -i '' "s/^#define JPEG_FILE_BUF_SIZE .*/#define JPEG_FILE_BUF_SIZE $FILEBUF/" "$W/JPEGDEC.h"
[ -n "${FILEHW:-}" ]  && sed -i '' "s/^#define FILE_HIGHWATER .*/#define FILE_HIGHWATER $FILEHW/" "$W/JPEGDEC.h"
cp "$HERE"/board/*.c "$HERE"/board/*.h "$HERE"/board/*.cpp "$W/"
COMMON=(-mthumb $ARCH "@$G/device.opt" -I"$G" -I"$W" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -w -ffunction-sections -fdata-sections -D__MCUXPRESSO -DZB_STACK_BYTES="$STACK")
CXXF=(-x c++ -std=c++11 -fno-exceptions -fno-rtti)
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -std=gnu11 -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -std=gnu11 -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l222x_ticlang.c" -o o/startup.o
cc1 -O2 "${COMMON[@]}" -std=gnu11 -c "$W/board.c" -o o/board.o
cc1 "$OPT" "${COMMON[@]}" -std=gnu11 -c "$W/main.c" -o o/main.o
cc1 "$OPT" "${COMMON[@]}" "${CXXF[@]}" -c "$W/jd_core.cpp" -o o/jd_core.o
cc1 "$OPT" "${COMMON[@]}" "${CXXF[@]}" -c "$W/JPEGDEC.cpp" -o o/JPEGDEC.o
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > linker.cmd
[ $ok = 1 ] && "$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -Wl,--heap_size=0 -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,jpegdec.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o jpegdec.out >> build.log 2>&1 || ok=0
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit|will not fit" build.log | head -20; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' jpegdec.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
sz() { python3 -c "import re,sys;m=open('jpegdec.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
read RAMLEN RAMUSED <<< "$(sz SRAM)"; read FLLEN FLUSED <<< "$(sz FLASH)"
IMGB=$(python3 - "$W/jd_images.h" <<'P'
import re,sys; print(sum(int(x) for x in re.findall(r"img_\w+\[(\d+)\]", open(sys.argv[1]).read())))
P
)
echo "mspm0l2228 jpegdec opt=$OPT pixbuf=${PIXBUF:-2048} filebuf=${FILEBUF:-2048} filehw=${FILEHW:-1536} flash_used=$FLUSED flash_len=$FLLEN image_bytes=$IMGB ram_used=$RAMUSED ram_len=$RAMLEN stack_bytes=$STACK" | tee size.txt
echo "built $B/jpegdec.out"
