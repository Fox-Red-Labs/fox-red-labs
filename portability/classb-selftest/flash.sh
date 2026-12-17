#!/bin/bash
# Write the self-test image, then blank the two flash pages the test keeps state in (the learned CRC at STL_CRC_SLOT and the watchdog marker at
# STL_MARKER_ADDR), so the first run of a new image starts the way RUN-PLAN.md says. Writes main flash only: no mass erase, no NONMAIN.
#   PROBE=<probe serial> CCXML=<DSLite target file for that probe> DSLITE=<DSLite binary> OPENOCD=<xPack OpenOCD binary> bash flash.sh <image.out> [slot-addr] [marker-addr]
# Defaults: slot 0x1F000 (0x3F000 on the L2228), marker 0x1F800. Both are 1 kB flash sectors. IMG_END is the last byte of the image (the highest PT_LOAD address plus its size, minus 1): the end of the main-flash range DSLite erases for the image. Back the board up first.
set -e
IMG="${1:?image .out}"; SLOT="${2:-0x1F000}"; MARK="${3:-0x1F800}"; : "${PROBE:?}" "${CCXML:?}" "${DSLITE:?}" "${OPENOCD:?}"
# 1. blank the state pages (a halted chip, OpenOCD sector erase); 2. DSLite writes the image and runs it: that run is the first boot of the new image.
"$OPENOCD" -f interface/xds110.cfg -c "adapter serial $PROBE" -c "adapter speed 2500" -f target/ti_mspm0.cfg -c init -c halt \
  -c "flash erase_sector 0 $((SLOT / 1024)) $((SLOT / 1024))" -c "flash erase_sector 0 $((MARK / 1024)) $((MARK / 1024))" \
  -c "mdw $SLOT 2" -c "mdw $MARK 2" -c shutdown 2>&1 | grep "^0x\|erased"
"$DSLITE" flash -c "$CCXML" -s "FlashEraseSelection=Erase MAIN memory sectors by range (specify below)" -s "FlashEraseSectorsStartAddress=0" -s "FlashEraseSectorsEndAddress=${IMG_END:?set IMG_END}" -s "VerifyAfterProgramLoad=Fast verification" -u -e -f -v "$IMG"
