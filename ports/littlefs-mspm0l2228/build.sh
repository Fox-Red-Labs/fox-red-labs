#!/bin/bash
# bash build.sh [demo|powerloss|format]   (default demo). BUILD ONLY: never touches a probe or a board.
#   demo       boot counter, log, directory listing, timings
#   powerloss  same boot steps, then a write loop for the host's reset test
#   format     powerloss image that formats the file system on every boot (flash it once for a clean start)
# littlefs comes from third-party/littlefs (v2.11.3, unmodified). Output: out/<mode>/littlefs-<mode>.out, size lines in out/<mode>/size.txt
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; cd "$HERE"
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
SYSCFG_TOOL="${SYSCONFIG_DIR:+$SYSCONFIG_DIR/sysconfig_cli.sh}"
[ -x "${SYSCFG_TOOL:-}" ] || SYSCFG_TOOL="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)"
OPT=${OPT:--Os}; MODE=${1:-demo}
LFS="$REPO/third-party/littlefs"; CLANG="$CC/bin/tiarmclang"
O=out/$MODE; G=out/gen; mkdir -p $O $G
if ! cmp -s board/lfs.syscfg $G/lfs.syscfg; then
  find $G -mindepth 1 -delete; cp board/lfs.syscfg $G/lfs.syscfg
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/lfs.syscfg" > out/sysconfig.log 2>&1 || { tail -8 out/sysconfig.log; exit 1; }
fi
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
DEFS="-DLFS_NO_MALLOC -DLFS_NO_ASSERT -DLFS_NO_DEBUG -DLFS_NO_WARN -DLFS_NO_ERROR"
case $MODE in powerloss) DEFS="$DEFS -DPOWERLOSS" ;; format) DEFS="$DEFS -DPOWERLOSS -DFORCE_FORMAT" ;; esac
CF="$OPT $ARCH @$G/device.opt -Wall -w -ffunction-sections -fdata-sections $DEFS -I$LFS -Iapp -I$G -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source"
for f in $LFS/lfs.c $LFS/lfs_util.c app/main.c app/lfs_flash.c app/hal.c $G/ti_msp_dl_config.c; do "$CLANG" $CF -c $f -o $O/$(basename $f .c).o; done
"$CLANG" $CF -c $SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l222x_ticlang.c -o $O/startup.o
"$CLANG" $ARCH -Wl,-u,_c_int00 $O/*.o -Wl,--unused_section_elimination=on -Wl,--heap_size=0 -l$G/device.cmd.genlibs -L$SDK/source $G/device_linker.cmd \
  -Wl,-m,$O/littlefs-$MODE.map -Wl,--rom_model -L"$CC/lib" -llibc.a -o $O/littlefs-$MODE.out
{ echo "== whole image"; "$CC/bin/tiarmsize" $O/littlefs-$MODE.out
  echo "== littlefs only (lfs.o + lfs_util.o)"; "$CC/bin/tiarmsize" $O/lfs.o $O/lfs_util.o
  echo "== block device (lfs_flash.o)"; "$CC/bin/tiarmsize" $O/lfs_flash.o; } | tee $O/size.txt
