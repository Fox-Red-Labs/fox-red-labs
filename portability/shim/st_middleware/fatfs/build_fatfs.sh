#!/bin/bash
# Device builds for the FatFs tests. Builds only.
#   BOARD=mspm0g3507|mspm0g3519  MW=<fetch folder>  build_fatfs.sh ram|sd
# ram needs 96 kB of RAM for the disk plus FatFs: it fits the G3519 (128 kB), not the G3507 (32 kB), which is why that build is the G3519's only.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; RT="$HERE/../freertos"; : "${MW:?MW = the folder st_middleware/fetch.sh filled}"
FF="$MW/mw/STM32CubeF4-FatFs/src"; BOARD="${BOARD:-mspm0g3519}"
case "$BOARD" in mspm0g3519) SC="$RT/test/g3519.syscfg";; *) SC="$HERE/../../stm32hal_on_mspm0/test/selftest.syscfg";; esac
case "${1:?ram|sd}" in
  ram) NO_RTOS=1 BOARD=$BOARD "$RT/build_rtos.sh" fatfs_ram_$BOARD "$SC" "$HERE/test/fatfs_ram_main.c" "$HERE/test/test_ramdisk.c" "$HERE/ram_diskio.c" "$FF/ff.c" "$FF/ff_gen_drv.c" "$FF/diskio.c" -DFR_BOARD -I"$HERE" -I"$FF";;
  sd)  NO_RTOS=1 BOARD=$BOARD "$RT/build_rtos.sh" fatfs_sd_$BOARD "$SC" "$HERE/test/fatfs_sd_main.c" "$HERE/sd_spi_diskio.c" "$FF/ff.c" "$FF/ff_gen_drv.c" "$FF/diskio.c" -I"$HERE" -I"$FF";;
esac
