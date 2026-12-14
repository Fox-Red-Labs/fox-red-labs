# Zephyr drivers on the LP-MSPM33C321A and LP-AM13E230: what runs, what hangs, what is missing

**Short answer.** On the LP-MSPM33C321A, Zephyr's console UART and GPIO ran from the open TI pull requests (PRs) on one board (`hello_world` and the GPIO tests), and the I2C probe ran on two boards. The I2C read hang is fixed in the driver: a read with no device on the bus returns -5 (`-EIO`) at once instead of hanging (not timed; the driver's timeout constant is 100 ms). Of Zephyr's `gpio_basic_api` suite, `test_gpio_config_trigger` and `test_gpio_config_twice_trigger` pass; `gpio_port` fails without a jumper wire (see Gotchas), and the twister log also shows `drivers.gpio.device_runtime_pm FAILED: Unknown Error`, which was not looked into (`logs/m33-gpio_basic_api-twister.txt`). The other loopback tests wait for wires. Counter, PWM and watchdog have devicetree nodes in an open PR but no driver that builds, flash, ADC, entropy and hwinfo do not exist, and the LP-AM13E230 printed nothing and then stopped answering the debugger. The CC2755P10 has no upstream Zephyr SoC and was not touched. Nothing here is sent upstream.

**Newer Zephyr already has the console and GPIO.** Zephyr `main` of 2026-12-07 (commit `2187a85b3e7`) has the MSPM33 console, GPIO and LEDs, so you no longer need the UART and GPIO PRs: see [experiment E30](../../../docs/experiments/2026-12-07-mspm33-zephyr-upstream.md). `main` still has no I2C node for this chip, so this page is the PR route for I2C. The table below describes `main` of 2026-10-20 plus PRs; the AM13 "stub, no console" statement is also as of 2026-10-20. Questions and answers: [mspm33c321a/FAQ.md](../../../mspm33c321a/FAQ.md). Experiment page: [E344](../../../docs/experiments/2026-11-13-zephyr-m33-drivers.md).

Terms: [docs/vocab.md](../../../docs/vocab.md). Here, PR is a pull request on GitHub; UNICOMM is TI's combined UART, I2C and SPI block on these chips; NACK is the "no device answered" bit an I2C controller sets when nobody acknowledges the address; twister is Zephyr's test runner; `hal_ti` is the Zephyr module that carries TI's DriverLib. Run 2026-11-13 on an Intel Mac, two XDS110 probes on LP-MSPM33C321A boards and one on an LP-AM13E230, Zephyr `main` at `1405adc9a` plus open PRs, GCC 12.2 from Zephyr SDK 0.17.4 (`cross-compile`). Each board was backed up with `tools/benchmark/backup.py` before its first write (the result rows say verified); the backup files are kept outside the repo, so this folder holds no copy.

## What each chip has

| Block | LP-MSPM33C321A | LP-AM13E230 | CC2755P10 |
|---|---|---|---|
| Board and SoC in Zephyr main | Yes (stub: clocks, flash node, CRC) | Yes (stub, no console) | No SoC, no board; TI's own fork has one |
| UART console | Runs with PR 110526 (also in 116768 and 119347) | Builds with the same PR; silent on the board | Not done |
| GPIO | Runs with PR 118511 | Not done | Not done |
| I2C | PR 110526; read hang fixed here (below) | Same driver, not run | Not done |
| SPI | PR 119347; conflicts with 110526 | Not run | Not done |
| Counter, PWM, watchdog | Nodes only (PR 119487, 120222); drivers need `hal_ti`'s M33 DriverLib | Not run | Not done |
| Flash, NVS, ADC, entropy, hwinfo | No driver | No driver | Not done |

## The I2C read hang

`i2c_ti_unicomm.c` (PR 110526) never read the controller's error flag and had no timeout. A zero-byte scan write returned success for every address (the 112-address result is not saved) and a read of a device that did not answer polled the empty receive FIFO forever. `i2c-nack-timeout.diff` makes every wait end on the NACK flag (`-EIO`) or after 100 ms (`-ETIMEDOUT`). The `apps/i2c_probe` app scans with a 1-byte `i2c_read` per address (0x08 to 0x77), not a zero-byte write, because the UNICOMM mode on these pins cannot send an address-only frame. On both boards the scan finds nothing, and write, read and write_read at 0x44 each return -5 at once (not timed), with the console alive (`logs/m33-i2c_probe-M3010001.txt`, `-M3010002.txt`). Not shown: a read that returns data, since nothing on either board answered at 0x44 (the BoosterPack is not seated or not the Education pack). The hang itself was seen on the console with the unfixed driver; its log was not saved. The same hang in MicroPython has its own entry in the FAQ.

## Run it

Set `ZW` to an empty folder with about 1.5 GB free (a blobless clone; the first checkout takes about 10 minutes), and run everything from the repo root. Nothing below was re-run from a clean machine for this page; the scripts are the ones used on 2026-11-13, with paths from that bench.

Edit first, in `build-m33.sh` and `twister-m33.sh` (same lines at the top): `ZW=` (their value is the bench's folder), the `CROSS_COMPILE=` path (the `arm-zephyr-eabi-` prefix inside your Zephyr SDK 0.17.4), the Ninja folder at the end of the `PATH=` line, and `. $ZW/.venv/bin/activate`. In `runone.sh` and `frl_flash.sh`: the `xds110reset` path (inside your CCStudio install), and in `runone.sh` the `PY=` default. In `hwmap-m33.yaml`: replace the lab's serial in `id`, `probe_id` and inside `serial` with `<probe serial>`, your probe's serial (`python3 tools/frl/frl.py detect` lists it). `mkhex.sh` has its own `OBJCOPY` default to edit if you use it.

```bash
ZW=$HOME/zephyr-m33                                    # your folder
M33=portability/zephyr-drivers/m33
$M33/zephyr-tree-m33.sh $ZW                            # clones into $ZW/zephyr: base + PRs + the fix; it also adds cross-compile to both board yaml files
ln -s zephyr $ZW/zfull                                 # build-m33.sh and twister-m33.sh look in $ZW/zfull
python3 -m venv $ZW/.venv && . $ZW/.venv/bin/activate
pip install west -r $ZW/zephyr/scripts/requirements.txt
cd $ZW/zephyr && west init -l . && west update hal_ti cmsis_6 picolibc --narrow -o=--depth=1; cd -
$M33/build-m33.sh lp_mspm33c321a samples/hello_world hello          # build dir: $ZW/m33-out/hello
$M33/build-m33.sh lp_mspm33c321a "$PWD/$M33/apps/i2c_probe" i2c_probe
python3 tools/benchmark/backup.py save mspm33c321a --probe <probe serial>   # before the first write: flashing erases the program on the board
$M33/runone.sh $ZW/m33-out/hello <probe serial> 10                   # frl flash the build's zephyr.elf, reset, print the console
$M33/twister-m33.sh tests/drivers/gpio/gpio_basic_api gpio           # Zephyr's own suite on the board (hwmap-m33.yaml, frl_flash.sh)
```

| File | What |
|---|---|
| `zephyr-tree-m33.sh` | Builds the exact tree: base `1405adc9a`, PR heads `3868a23ad` (110526) and `947aac340` (118511), the fix |
| `i2c-nack-timeout.diff` | The I2C fix |
| `apps/i2c_probe/` | Scan and read app with a PB12/PB13 overlay |
| `frl_flash.sh`, `hwmap-m33.yaml`, `twister-m33.sh` | Twister on hardware through `frl flash` |
| `gpio_basic_api-lp_mspm33c321a.overlay` | One-pin GPIO overlay (PC27 as both output and input; `gpio_port` fails by design: see below) |
| `logs/` | Console and twister captures |

## Gotchas

Each row has a FAQ entry with the exact string: [mspm33c321a/FAQ.md](../../../mspm33c321a/FAQ.md).

| What you see | Cause | Do this |
|---|---|---|
| Twister filters every scenario for the TI board with `Not supported by the toolchain: cross-compile` (this string is not saved in a log) | The board yaml files list only the `zephyr` SDK variant in `toolchain:` | `zephyr-tree-m33.sh` already seds `cross-compile` into both board yaml files; if you use your own tree, add it yourself |
| Twister filters every scenario for a TI board | The `platform_allow` lists in the tests' `testcase.yaml` do not name the TI boards | Pass `--force-platform` (`twister-m33.sh` does); scenarios for other vendors then fail to build and can be ignored |
| `gpio_basic_api` `gpio_port`: `FATAL output pin not wired to input pin? (out high => in low)` with one pin as out and in | The test reconfigures the same pin from output to input, so it cannot loop back | Jumper two pins (the bench plan in the experiment page uses PB0 to PB1; not tried) |
| `DSLite flash` after the AM13 Zephyr image: `Error -615`, no SWD header | The LP-AM13E230 stopped answering DSLite after the image ran; cause not traced | TI's OpenOCD at 100 kHz still attached: `am13e230/tools/attach_slow.sh` reads main flash, then the saved image was written back with `flash write_image erase` and DSLite connected again (record, [FAQ](../../../am13e230/FAQ.md#after-flashing-a-zephyr-hello_world-built-with-pr-110526-on-the-lp-am13e230-the-console-is-silent-and-dslite-says-error--615-how-do-you-get-the-board-back)). The write erases main flash, so back the board up first |
| Build of the PWM driver: `fatal error: ti/driverlib/dl_timera.h: No such file or directory` | `pwm_mspm0.c` includes MSPM0 DriverLib, and `hal_ti` has no MSPM33 copy; the counter driver is the same kind of failure per the results row (its log is not saved) | Needs the MSPM33 DriverLib in `hal_ti` (not ours to add). Log: `ports/micropython/zephyr-mspm33c321a/logs/build-pwm-attempt.txt` |

## Not checked

SPI, I2C reads with data, 400 kHz, UART tests, anything on counter, PWM and watchdog, the flash controller, GPIO and `hello_world` on the second MSPM33 board (only the I2C probe ran there), the CC2755P10. The AM13 Zephyr image does not run on the board.

## License

Zephyr is Apache-2.0. The pull requests are their authors' work. The scripts, app and fix are this repo's, in Zephyr style for later review; no pull request has been opened (TI's contribution policy is checked first).
