# Zephyr drivers on the LP-MSPM33C321A and LP-AM13E230: what runs, what hangs, what is missing

**Short answer.** On the LP-MSPM33C321A, Zephyr's console UART and GPIO run on two boards from the open TI pull requests, and the I2C read hang is fixed in the driver: a read with no device on the bus now returns -5 (`-EIO`) in under 100 ms instead of hanging. Two Zephyr GPIO test cases pass; the loopback tests wait for wires. Counter, PWM and watchdog have devicetree nodes in an open pull request but no driver that builds, flash, ADC, entropy and hwinfo do not exist, and the LP-AM13E230 printed nothing and then stopped answering the debugger. The CC2755P10 has no upstream Zephyr SoC and was not touched. Nothing here is sent upstream.

Terms: [docs/vocab.md](../../../docs/vocab.md). Run 2026-11-13 on an Intel Mac, probes M3010001 and M3010002 (LP-MSPM33C321A) and AL130001 (LP-AM13E230), Zephyr `main` at `1405adc9a` plus open pull requests, GCC 12.2 from Zephyr SDK 0.17.4 (`cross-compile`). Every board was backed up first (main flash read twice, identical).

## What each chip has

| Block | LP-MSPM33C321A | LP-AM13E230 | CC2755P10 |
|---|---|---|---|
| Board and SoC in Zephyr main | Yes (stub: clocks, flash node, CRC) | Yes (stub, no console) | No SoC, no board; TI's own fork has one |
| UART console | Runs with PR 110526 (also in 116768 and 119347) | Builds with the same PR; silent on the board | Not done |
| GPIO | Runs with PR 118511 | Not done | Not done |
| I2C | PR 110526; read hang fixed here (below) | Same driver, not run | Not done |
| SPI | PR 119347; conflicts with 110526 | Not run | Not done |
| Counter, PWM, watchdog | Nodes only (PR 119487, 120222); drivers need hal_ti's M33 DriverLib | Not run | Not done |
| Flash, NVS, ADC, entropy, hwinfo | No driver | No driver | Not done |

## The I2C read hang

`i2c_ti_unicomm.c` (PR 110526) never read the controller's error flag and had no timeout. A zero-byte scan write returned success for all 112 addresses, and a read of a device that did not answer polled the empty receive FIFO forever. `i2c-nack-timeout.diff` makes every wait end on the NACK flag (`-EIO`) or after 100 ms (`-ETIMEDOUT`). The `apps/i2c_probe` app on both boards: 1-byte scan finds nothing, write, read and write_read at 0x44 each return -5, the console stays alive (`logs/m33-i2c_probe-M3010001.txt`, `-M3010002.txt`). Not shown: a read that returns data, since nothing on either board answered at 0x44 (the BoosterPack is not seated or not the Education pack). The hang itself was seen on the console with the unfixed driver; its log was not saved.

## Run it

```bash
portability/zephyr-drivers/m33/zephyr-tree-m33.sh $ZW         # Zephyr tree: base + PRs + the fix (blobless clone, slow first checkout)
cd $ZW/zephyr && west init -l . && west update hal_ti cmsis_6 picolibc --narrow -o=--depth=1
build-m33.sh lp_mspm33c321a samples/hello_world hello          # edit ZW and the toolchain path at its top
python3 tools/benchmark/backup.py save mspm33c321a --probe M3010001
runone.sh <build dir> M3010001 10                              # frl flash the build's zephyr.elf, reset, print the console
twister-m33.sh tests/drivers/gpio/gpio_basic_api gpio         # Zephyr's own suite on the board (hwmap-m33.yaml, frl_flash.sh)
```

| File | What |
|---|---|
| `zephyr-tree-m33.sh` | Builds the exact tree: base `1405adc9a`, PR heads `3868a23ad` (110526) and `947aac340` (118511), the fix |
| `i2c-nack-timeout.diff` | The I2C fix |
| `apps/i2c_probe/` | Scan and read app with a PB12/PB13 overlay |
| `frl_flash.sh`, `hwmap-m33.yaml`, `twister-m33.sh` | Twister on hardware through `frl flash` |
| `gpio_basic_api-lp_mspm33c321a.overlay` | One-pin GPIO overlay (fails by design: see below) |
| `logs/` | Console and twister captures |

## Gotchas

| What you see | Cause | Do this |
|---|---|---|
| Twister filters every scenario: "Not supported by the toolchain: cross-compile" | The board files list only the `zephyr` SDK variant | Add `cross-compile` to the board's `toolchain:` list in your copy |
| Twister filters every scenario for a TI board with `--force-platform` unset | `platform_allow` lists in `tests.yaml` do not name the TI boards | Pass `--force-platform`; scenarios for other vendors then fail to build and can be ignored |
| `gpio_basic_api` `gpio_port`: "output pin not wired to input pin? (out high => in low)" with one pin as out and in | The test reconfigures the same pin from output to input, so it cannot loop back | Jumper two pins (PB0 to PB1 per the PR overlay) |
| `DSLite flash` after the AM13 Zephyr image: `Error -615`, no SWD header | The LP-AM13E230 stopped answering after the image ran; cause not traced | Hands: hold S5, tap S1, release S5 (`am13e230/FAQ.md`), then restore from the backup |
| `i2c_ti_unicomm` counter/PWM driver build: `ti/driverlib/dl_timera.h: No such file` | `hal_ti` carries DriverLib for the MSPM0 only | Needs the MSPM33 DriverLib in `hal_ti` (not ours to add) |

## Not checked

SPI, I2C reads with data, 400 kHz, UART tests, anything on counter, PWM and watchdog, the flash controller, the second MSPM33 board beyond hello and the I2C probe, the CC2755P10. The AM13 Zephyr image does not run on the board.

## License

Zephyr is Apache-2.0. The pull requests are their authors' work. The scripts, app and fix are this repo's, in Zephyr style for later review; no pull request has been opened (TI's contribution policy is checked first).
