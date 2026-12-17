# Results and design detail, ChibiOS on the LP-MSPM0G5187

Terms: [vocab](../../docs/vocab.md).

Detail behind [README.md](README.md). 1 kB = 1,024 bytes; exact byte counts are in `logs/size.txt` and `logs/size-eeprom.txt`. Checked 2026-12-14. Rows are in `RESULTS-ROWS.csv`.

## Flash and RAM

| Image | Flash | RAM |
|---|---|---|
| Stage 1, RT suite | 34.3 kB | 10.3 kB |
| With HAL (PAL, SERIAL) | 36.2 kB | 10.3 kB |
| USB CDC (no test suite) | 15.6 kB | 10.1 kB |
| HID typing | 13.9 kB | 8.8 kB |
| Flash EEPROM | 12.1 kB | 8.6 kB |

The chip has 128 kB of flash and 32 kB of RAM. RAM is mostly buffers set by the build: a 4 kB kernel heap (`board/chconf.h`) and a 1 kB main stack (`build.sh`). RAM per kernel object (test 12.12): 144 B for the OS, 76 B per thread, 12 B per semaphore, 16 B per mutex.

## Speed

Scores per MHz against the [AM13 port](../chibios-am13/README.md) (Cortex-M33, 200 MHz, same suite and tick) and ChibiOS's published STM32G4 report (Cortex-M4F, 170 MHz, tickless, GCC; `third-party/chibios/doc/quality/rt/unittest/`). Different core, compiler, flash and tick mode, so this shows what the port gives, not a verdict. The causes of the lower per-MHz rates were not isolated.

| Benchmark (test case) | G5187 80 MHz | per MHz | AM13 per MHz | Ratio to AM13 | Ratio to G4 |
|---|---|---|---|---|---|
| Context switch (12.4) | 718,432 | 8,980 | 11,162 | 0.80 | 0.83 |
| Messages (12.1) | 228,488 | 2,856 | 3,655 | 0.78 | 0.66 |
| Thread create and exit, full cycle (12.5) | 132,000 | 1,650 | 2,438 | 0.68 | 0.64 |
| Mass reschedule (12.7) | 64,058 | 801 | 1,127 | 0.71 | 0.63 |
| Round-robin reschedule (12.8) | 483,980 | 6,050 | 7,251 | 0.83 | 0.79 |
| Virtual timers set and reset (12.9) | 620,888 | 7,761 | 14,802 | 0.52 | 1.06 |
| Semaphore wait and signal (12.10) | 1,398,180 | 17,477 | 23,333 | 0.75 | 0.38 |
| Mutex lock and unlock (12.11) | 683,752 | 8,547 | 14,679 | 0.58 | 0.63 |

All lines were identical in the 3 runs (`logs/compare-am13.txt`, `logs/compare-g4.txt`).

## Kernel clock

The tick runs 0.53 percent fast against the Mac: a line fit of 33 lines over 318 s gives slope 1.00529 (`logs/rt-clock.txt`).

## USB

Run medians were 549.3, 554.4 and 546.6 kB/s each way, 15 of 15 blocks matching (`logs/usb-proof-run1.txt` to `run3.txt`). The Mac listed the device 0.498 s after a flash and 0.876 and 0.903 s after reset-line pulses, host delays included.

CherryUSB on the same board and Mac measured 558 kB/s with 64-byte transfers in a CDC plus HID image of 10.4 kB flash and 4.8 kB RAM (`../cherryusb-mspm0/logs/size.txt`). This driver is within 2 percent. The ChibiOS image is larger because it carries a kernel and the HAL.

Blocks of 8, 32, 128 and 256 kB ran at 536.8, 540.9, 547.5 and 547.4 kB/s (`logs/usb-throughput-fit.txt`), so the rate is flat from 32 kB up and no start-up effect shows. Full-speed bulk with 64-byte packets tops out at 1,187.5 kB/s one way, so the echo (each byte both ways) is about 92 percent of it (computed, not measured).

The image prints kernel ticks at each USB event. From the pull-up going on to the configured state took 0.66, 0.60 and 0.53 s in 3 runs, of which the bus reset arrives after 0.47 to 0.61 s, so the wait is the host's (`logs/usb-ticks1.txt` to `usb-ticks3.txt`; ticks at 10 kHz, kernel clock 0.5 percent fast).

## How it is put together

- **Kernel.** ChibiOS's ARMv6-M port compiles with TI Arm Clang and runs as it is. The processor description (`chibios-port/os/common/startup/ARMCMx/devices/MSPM0G518X/cmparams.h`) says Cortex-M0, 2 priority bits, 32 vectors.
- **Start-up.** The SDK's start-up and linker file are used. They enter `main()` on the main stack while ChibiOS runs threads on the process stack (PSP), so `main()` is a 6-instruction assembly stub (`board/main_rt.c`) that loads PSP with a static array, sets CONTROL and jumps to `ch_main()`. That calls SysConfig's `SYSCFG_DL_init()` with interrupts off, then `halInit()` and `chSysInit()`.
- **HAL port `os/hal/ports/TI/MSPM0`.** `hal_lld` (clock points, SysTick), `hal_pal_lld` (GPIOA and GPIOB, IOMUX table from `host/gen_pincm.py`), `hal_serial_lld` (UC0 as `SD1`, baud divisors, FIFOs, interrupts) and `hal_usb_lld`. Pin mux and clocks still come from the SysConfig file. Board code is about 60 lines, PAL, SERIAL and the tick about 350, the USB driver about 480 (non-comment lines).
- **USB driver.** The MUSB core sits 0x2000 bytes into the USBFS0 block behind a TI wrapper with one NVIC line. Endpoint 0 is run by software status stages, SET_ADDRESS is applied after the status packet (`USB_LATE_SET_ADDRESS`), and the HAL's own EP0 state machine, transfer bookkeeping and CDC class code are used unchanged. Endpoints 1 to 7 get separate 64-byte TX and RX FIFOs in the 2 kB FIFO RAM. A packet that arrived before a read was armed stays in the FIFO, so arming a read pends the interrupt and the handler scans every armed endpoint.
- **Not done in the driver:** DMA, isochronous endpoints (set up, not tested), suspend and resume (callbacks wired, not exercised), remote wake-up.
- **HID step.** `board/main_hid.c`: an HID interface with a vendor-defined usage page (so macOS does not type into its own windows) and an 8-byte report in the boot keyboard layout; a thread sends key-down and key-up reports for a fixed string.
- **Changes to upstream:** none to ChibiOS's files. The configuration files are the AM13 port's copies of ChibiOS's STM32L552 demo files, with `CH_CFG_USE_TM` FALSE and `CH_CFG_MEMCORE_SIZE` 4096.

## Files

| Path | What it is |
|---|---|
| `build.sh` | `bash build.sh rt`, `hal`, `usb` (CDC), `hid` or `eeprom`; writes `out/<stage>/chibios.out`, the map and the size lines. `OPT`, `LINKOPT`, `STACK` and `HEAP` change the build |
| `flash.sh` | writes, verifies and starts an image with DSLite, main flash only |
| `board/` | `main_*.c` per stage, `board.c`, `board.h`, `eeprom_flash.c`, the `*conf.h` files, two SysConfig files |
| `chibios-port/` | the HAL port and the processor description, laid out as they would sit in the ChibiOS tree |
| `host/` | `capture.py`, `parse_rt.py`, `compare.py`, `clock.py`, `hal_test.py`, `usb_check.py`, `run3.sh`, `hid_check.py`, `eeprom_cut.py`, `gen_pincm.py` |
| `logs/` | every run, size and comparison quoted here |
| `../../third-party/chibios/` | upstream ChibiOS 21.11.5, not edited |

## Flash-backed EEPROM emulation

`board/eeprom_flash.c`, `board/eeprom_flash.h`, `board/main_eeprom.c`, `bash build.sh eeprom`. Two pages of 2 kB at 0x1F000, one 8-byte flash word per record, page header written last, 128 virtual words. The build passes `CORTEX_ALTERNATE_SWITCH=TRUE`; no log isolates its effect.

**Lost second words.** Two back-to-back program commands lost every second word while reporting success. With no pause between writes only every second word read back (`logs/eeprom-flash-probe-before.txt`); after the code waits for CMDINPROGRESS to clear around each command (`settle()`), 12 of 12 words read back (`logs/eeprom-flash-probe.txt`) and the 5-pass test read back 0 wrong (`logs/eeprom-inject-run3.txt`).

**Earlier stop.** `logs/torn-write-nmi.txt` records a first image whose core sat in `NMI_Handler` (xPSR exception 2) with no console output, and a flash dump with erased words between valid records. That log says the cause is not proven; its dump matches the lost-word fault above, and nothing in the logs separates the two explanations.

**Torn-word defence (built, never triggered by a real torn word).** The start-up scan reads each record through `rd()`. A flash double-error read raises the SYSCTL non-maskable interrupt (NMIIIDX 5 = FLASHDED, NMIRIS bit 4, cleared through NMIICLR; SDK header `ti/devices/msp/peripherals/m0p/sysctl/hw_sysctl_mspm0g518x.h`). The handler counts it, `rd()` sees the count move and reports the slot torn, and the scan treats the slot as used and goes on. A torn page header makes that page invalid, so the other page stays active. The SDK's read-verify command compares against data the caller already knows, which a start-up scan does not have, so it was not used. A build with `-DTORN_INJECT` programs two slots with the ECC byte forced to 0xFF and 0x00; both read back cleanly with `ded_nmi=0` and `bad_records=2` (`logs/eeprom-inject-run2.txt`), so the injection does not make a torn word and the NMI path is untested on this chip.

**Reset-during-write test.** `host/eeprom_cut.py` waits for "EE WRITE START", waits a random 100 to 1,400 ms, pulses the probe reset line, reads the next boot, 40 times, then one uninterrupted boot. The image runs 40 write passes per boot (about 1.7 s of writing) so a reset lands inside a burst; with the default 5 passes (about 0.2 s) only 3 of 180 resets did (`logs/five-pass/`). The image `main_eeprom.c` sleeps 1 s after the console starts, so a debugger can halt the image before its first flash read.

| Run | Resets | Survived | Hangs | Wrong words | Boots cut mid-pass | Words one generation old | Torn words skipped | Final boot |
|---|---|---|---|---|---|---|---|---|
| 1 | 40 | 40 | 0 | 0 | 24 | 731 | 0 | EE RESULT PASS |
| 2 | 40 | 40 | 0 | 0 | 27 | 1,118 | 0 | EE RESULT PASS |
| 3 | 40 | 40 | 0 | 0 | 26 | 941 | 0 | EE RESULT PASS |

Each log (`logs/eeprom-cut-run1.txt` to `run3.txt`) ends in a `CUT SUMMARY` line. "Boots cut mid-pass" counts boots whose VERIFY line shows words from the older generation (counted from the VERIFY lines); a reset inside a single flash command is a subset and cannot be seen separately. A mixed boot is allowed (the older generation is the last completed write) and read back `wrong=0`.

Not shown: a real torn word, the FLASHDED NMI path firing, wear numbers, the default 5-pass image under mid-pass cuts.

## Board state during the EEPROM runs

Main flash and NONMAIN read back equal to the backup after the runs (`logs/eeprom-restore.txt`). One hang happened: a backup read stalled and the probe could not attach; one run of `tools/recovery/mspm0_reconnect.sh` brought it back (`logs/reconnect-g5187-1.txt`). No second hang.
