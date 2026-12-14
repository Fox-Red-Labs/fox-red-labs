#!/bin/bash
# The RAM-disk test on the host: ST's FatFs R0.12c and ff_gen_drv.c (fetched), this folder's ram_diskio.c and ffconf.h, the host C compiler.
#   run_native.sh <folder fetch.sh filled> [out folder]   prints the console lines and exits 0 on PASS
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; FF="${1:?folder fetch.sh filled}/mw/STM32CubeF4-FatFs/src"; OUT="${2:-${TMPDIR:-/tmp}/fr-fatfs-native}"; mkdir -p "$OUT"
cc -O1 -Wall -Wno-unused-function -I"$HERE" -I"$FF" -o "$OUT/test_ramdisk" "$HERE/test/test_ramdisk.c" "$HERE/ram_diskio.c" "$FF/ff.c" "$FF/ff_gen_drv.c" "$FF/diskio.c"
"$OUT/test_ramdisk"
cc -O1 -Wall -I"$HERE" -I"$FF" -o "$OUT/ramdisk_bounds_host" "$HERE/test/ramdisk_bounds_host.c" "$HERE/ram_diskio.c" "$FF/ff_gen_drv.c" "$FF/diskio.c"
"$OUT/ramdisk_bounds_host"
cc -O1 -Wall -Wno-unused-function -I"$HERE/test/host_fake" -I"$HERE" -I"$FF" -o "$OUT/sd_spi_fail_host" "$HERE/test/sd_spi_fail_host.c" "$HERE/sd_spi_diskio.c" "$FF/ff_gen_drv.c" "$FF/diskio.c"
"$OUT/sd_spi_fail_host"
