# FatFs with two disks that work on any board of the layer

Terms: [vocab](../../../../docs/vocab.md). **The RAM disk is proven on the host; the SD disk and every board build are builds only.** ST's FatFs package is ChaN's FatFs R0.12c plus ST's `ff_gen_drv.c` (`FATFS_LinkDriver`, `FATFS_UnLinkDriver`), `diskio.c` and the `Diskio_drvTypeDef` table. These are fetched and used as they are; nothing here rewrites them (`../fetch.sh`, pins in `../CORPUS-middleware.md`, license BSD-3-Clause).

## Files

| File | What it is |
|---|---|
| `ram_diskio.c`, `.h` | `RAMDISK_Driver`: a static array, 512-byte sectors, 192 sectors by default (ST's `f_mkfs` refuses fewer: 192 passes, 180 fails, measured) |
| `sd_spi_diskio.c`, `.h` | `SD_SPI_Driver`: SD and SDHC cards in SPI mode over `HAL_SPI_TransmitReceive`, `HAL_SPI_Transmit` and `HAL_GPIO_WritePin` only; set `fr_sd_spi` (SPI handle, chip-select pin) and link it |
| `sd_io_hal_spi.c` | the four `SD_IO_*` functions that ST's board support writes in `stm32xxxx_nucleo.c`; with them ST's own `stm32_adafruit_sd.c` and the application's `sd_diskio.c` run as they are |
| `ffconf.h` | a configuration for the tests; an ST project brings its own |
| `test/` | `test_ramdisk.c` (mkfs, mount, write 3 kB, read back and compare, list, delete), `fatfs_ram_main.c`, `fatfs_sd_main.c` |
| `run_native.sh`, `build_fatfs.sh` | the host run and the device builds |

An ST project changes nothing: add this folder's disk files to the build, call `FATFS_LinkDriver(&SD_SPI_Driver, path)` (or let ST's `sd_diskio.c` do it) and set the SPI handle and chip-select pin.

## Numbers

- Host RAM-disk test (`run_native.sh`, host C compiler, ST's `ff.c`): **8 of 8 checks, 3 of 3 runs** (`../logs/fatfs-native-ramdisk-run1.log` to `run3.log`).
- ST's `Applications/FatFs/*` on Nucleo boards: **11** of 36 files compile unchanged (`../logs/middleware-compile-2026-12-08.md`). The SD ones compile with ST's `stm32_adafruit_sd.c`; the USB-disk ones need ST's USB host library, which the layer does not have.
- Device builds (`../logs/fatfs-builds-2026-12-08.txt`): the SD test builds for the G3507 and the G3519. The RAM-disk test does not link on either: a 96 kB disk does not fit the 64 kB SRAM bank the generated linker file uses (the G3519 has a second bank that stays unused unless a project turns it on and maps it).

## Limits

The SD driver reads and writes one 512-byte block per command (CMD17, CMD24), no DMA, no CRC, no card-detect pin, no hot swap. The card starts at the slowest SPI setting and moves to `fast_prescaler` after init. Timing uses `HAL_GetTick`, so the tick must run (under the RTOS the SysTick or timer handler must call `HAL_IncTick`). On a board the SPI1 pins are PB9 SCLK, PB8 PICO, PB7 POCI; the chip select is PB6 in the test, an assumption to check against your wiring. No card has been tried.
