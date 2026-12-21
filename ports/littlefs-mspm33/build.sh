#!/bin/bash
# bash build.sh [demo|powerloss|format]   (default demo). BUILD ONLY: never touches a probe or a board. The modes are those of ports/littlefs-mspm0l2228.
# littlefs is third-party/littlefs (v2.11.3, unmodified); main.c is ports/littlefs-mspm0l2228/app/main.c with the banner and the fault report changed below.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; LFS="$REPO/third-party/littlefs"; SRC="$REPO/ports/littlefs-mspm0l2228/app"
MODE=${1:-demo}; B="$HERE/out/$MODE"; . "$REPO/ports/libcanard-mspm33/board/build_ram.sh"   # tools, SysConfig, cc1 (the CAN block it also sets up is unused)
DEFS=(-DLFS_NO_MALLOC -DLFS_NO_ASSERT -DLFS_NO_DEBUG -DLFS_NO_WARN -DLFS_NO_ERROR)
case $MODE in powerloss) DEFS+=(-DPOWERLOSS) ;; format) DEFS+=(-DPOWERLOSS -DFORCE_FORMAT) ;; esac
sed -i.bak -E 's/^--stack_size=[0-9]+/--stack_size=2048/' "$G/device_linker.cmd"
sed -e 's/MSPM0L2228 flash 0x30000 64x1kB/MSPM33C321A flash 0x100F0000 32x2kB/' "$SRC/main.c" > "$G/main.c"
for f in "$LFS/lfs.c" "$LFS/lfs_util.c" "$G/main.c" "$HERE/app/lfs_flash.c" "$HERE/app/hal.c"; do
  cc1 "${OPT:--Os}" "${COMMON[@]}" "${DEFS[@]}" -I"$LFS" -I"$HERE/app" -I"$SRC" -c "$f" -o "$B/o/$(basename "${f%.c}").o"; done
[ $ok = 1 ] && { "$CLANG" "${ARCH[@]}" -Wl,-u,_c_int00 "$B"/o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" "$G/device_linker.cmd" \
  "-Wl,-m,$B/littlefs-$MODE.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$B/littlefs-$MODE.out" >> "$B/build.log" 2>&1 || ok=0; }
[ $ok = 1 ] || { echo "BUILD FAILED"; grep -iE "error|undefined" "$B/build.log" | grep -v tiarmclang | head -20; exit 1; }
grep -E '^ +(BCR|BSL)_CONFIG ' "$B/littlefs-$MODE.map" | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
{ echo "== whole image"; "$CC/bin/tiarmsize" "$B/littlefs-$MODE.out"; echo "== littlefs only"; "$CC/bin/tiarmsize" "$B/o/lfs.o" "$B/o/lfs_util.o"; } | sed "s#$B/##" | tee "$B/size.txt"
