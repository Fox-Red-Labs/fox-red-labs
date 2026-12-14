# ST middleware on TI chips

Terms: [vocab](../../../docs/vocab.md). A CubeMX project brings an RTOS, a file system, a network stack and a USB device stack beside the HAL. This folder runs those on TI chips with the HAL layer in `../stm32hal_on_mspm0/`. ST's middleware is fetched (`fetch.sh`), never copied; pins and licenses are in `CORPUS-middleware.md`.

| Item | Folder | What ST code runs | Proof today |
|---|---|---|---|
| CMSIS-RTOS v1 and v2 | `freertos/` | `cmsis_os.h` and `cmsis_os2.h` projects over the FreeRTOS Kernel 11.2.0 of TI's MSPM0 SDK | 177 of 178 ST FreeRTOS example files compile unchanged; 42 of 44 applications link for the MSPM0G3507 and 42 of 44 for the MSPM0G3519; test program builds; **builds only** |
| FatFs | `fatfs/` | `FATFS_LinkDriver`, `Diskio_drvTypeDef`, ST's SD-over-SPI driver; a new SD disk and a RAM disk | RAM-disk test passes 8 of 8 on the host in 3 of 3 runs; 11 of 36 ST FatFs example files compile and link-check (12 compile; the USB-disk ones need ST's USB host library); SD disk **builds only** |
| LwIP glue | `lwip/` | the Ethernet HAL names `ethernetif.c` calls | 21 of 21 ST LwIP example files compile on Nucleo boards, 15 of them also with no call to a `HAL_ETH_*` function that has no body (103 of 291 compile on the other boards); no MAC, nothing links |
| USB device classes | `usb/` (code in `../stm32hal_on_mspm0/usb/`) | HID, custom HID and MSC bridges beside the CDC one | **builds only** |

The compile numbers come from one harness run with `--suite middleware` (`logs/middleware-compile-2026-12-08.md`, 1 log). The 793-file default set is unchanged; its result moves from 632 to 633 files because of the layer additions below (`logs/default-suite-check-2026-12-08.txt`).

## What an ST project changes

Nothing in its own files: `Src`, `Inc` and its own `FreeRTOSConfig.h`, `ffconf.h` and `lwipopts.h` stay. The build changes: the layer's force-included header, the SDK kernel in place of ST's, the include order of `freertos/README.md`, and this folder's disk and wrapper files. Added to the layer for these examples: the Cortex MPU calls, `HAL_PWREx_EnableOverDrive` and Cortex-M7 cache no-ops (`stm32_hal_cortex.h` and `.c`), the Ethernet names (`stm32_hal_eth.h`), and an optional include of the project's own `hal_conf.h` (`-DFR_APP_HAL_CONF`).

## Limits

- Builds only. Nothing here has run on a board; the programs in each `test/` folder are for a board run.
- ST's USB device library is under ST's SLA0044 license, which limits its use to ST devices as read here: the headers are read for the build and are not shipped.
- A compile or link proves names and call shapes, not timing, stack sizes or interrupts.
- USB host (a USB stick under FatFs) and a working Ethernet MAC are not covered.

## Run it

`./fetch.sh <scratch folder>` (about 1.5 GB), then `run_coverage.py --suite middleware --corpus <scratch folder> ...` in `../stm32hal_on_mspm0/coverage/`, `freertos/link_apps.py --mw <scratch folder> ...` for the link of every ST FreeRTOS application, and `fatfs/run_native.sh <scratch folder>` for the RAM-disk test on the host.
