<!-- experiment
id: E30
board: LP-MSPM33C321A
date: 2026-12-07
status: works
reached: verified
line: Zephyr 4.5.0 has the LP-MSPM33C321A but no console, LED or GPIO, so only silent images run; Zephyr main of 2026-12-07 adds the UART, GPIO, LEDs, CRC, watchdog, RTC and voltage reference nodes and a 160 MHz clock setting, and hello_world, blinky, synchronization and the CRC sample each printed the right text over the console in 3 of 3 runs; ADC, PWM, timers, SPI, I2C and DMA are not in the SoC file.
stop: no-software
-->
# Does upstream Zephyr run on the LP-MSPM33C321A, release and main?

**Short answer.** Yes on `main`, partly on the 4.5.0 release (checked on an Intel Mac with one LP-MSPM33C321A). Zephyr 4.5.0 has the LP-MSPM33C321A board, but its board file describes memory and flash only: `hello_world` and `synchronization` build and run with no output (the kernel tick rose, read with the debugger), and `blinky` does not build. Zephyr `main` of 2026-12-07 prints on the probe's back-channel UART, defines the three LEDs (blinky toggled the red one's pin, PC26, read with the debugger; no one looked at the LED) and has CRC, watchdog, RTC and voltage reference nodes enabled in the board file. Four apps ran on it, three resets each, all correct. `main` has no ADC, PWM, timer, SPI, I2C or DMA node for this chip (`mspm33c321a/zephyr-upstream/logs/devicetree-evidence.txt`; the other logs named below are in that folder).

Terms: [vocab](../vocab.md) (devicetree, DSLite, Zephyr, XDS110). Recipe and scripts: [mspm33c321a/zephyr-upstream/README.md](../../mspm33c321a/zephyr-upstream/README.md). 1 kB = 1,024 bytes.

**Question.** Does the board that Zephyr ships build and run the standard samples from a Mac, and what does the chip's devicetree offer?

**What was tried.** Checked 2026-12-07 on an Intel Mac with one LP-MSPM33C321A. Two checkouts of one Zephyr clone: tag `v4.5.0` and `main` at commit `2187a85b3e7`. The compiler was GCC 12.2 from Zephyr SDK 0.17.4 (`cross-compile` variant), with `hal_ti`, `cmsis_6` and `picolibc` as modules. Images were flashed with DSLite through `frl flash` (write and read-back), not `west flash`. The board's program was backed up with `tools/frl/frl.py backup` before the first write and written back at the end; the backup file is kept outside the repository.

| App (board `lp_mspm33c321a`) | Tree | Flash | RAM | Result |
|---|---|--:|--:|---|
| `samples/hello_world` | 4.5.0 | 10.1 kB | 3.9 kB | runs, silent; kernel tick rose in 3 of 3 runs (read with the debugger) |
| `samples/synchronization` | 4.5.0 | 11.4 kB | 6.3 kB | runs, silent; tick rose in 3 of 3 |
| `samples/basic/blinky` | 4.5.0 | | | does not build: `error: 'DT_N_ALIAS_led0_P_gpios_IDX_0_VAL_pin' undeclared here` (no `led0` alias) |
| `samples/hello_world` | main | 14.3 kB | 3.9 kB | banner in 3 of 3 runs |
| `samples/basic/blinky` | main | 17.3 kB | 4.0 kB | `LED state: ON` and `LED state: OFF` alternate in 3 of 3 runs; PC26 read high 3 times and low 3 times |
| `samples/synchronization` | main | 15.6 kB | 6.4 kB | 14 alternating thread lines in 3 of 3 |
| `samples/drivers/crc` | main | 28.3 kB | 6.0 kB | `CRC16-CCITT verification succeeded (expected 0x0000445c)` in 3 of 3 |

The console is on the probe's second serial port at 115200 baud. `CONFIG_PM` is not set in the `main` `hello_world` build (`logs/devicetree-evidence.txt`). The debug port stayed reachable for every flash and every tick read. The idle instruction was not checked. On 4.5.0 the CRC sample does not build either (`#error "No CRC sample variant selected"`).

**Expected against measured.** The expectation was written before any result (`EXPECTATION.txt`). Everything on 4.5.0 and the three console apps on `main` matched it. Two things did not: the CRC sample came out at 28.3 kB, above the 14 to 25 kB range written for the console apps, and `fade_led` compiled on both trees although the expectation said PWM samples would not build. The `main` board file has no `pwm` entry or alias, so there is no PWM LED for it to drive.

**What upstream supports today (SoC file `mspm33c.dtsi` and board file, `main` 2026-12-07).** Evidence: `logs/devicetree-evidence.txt`.

| Block | Node in the SoC file | Board file and use |
|---|---|---|
| Cortex-M33 core, 256 kB RAM, 1 MB flash | yes | memory map and kernel run; a flash controller node exists |
| Clocks (SYSPLL and HSCLK nodes) | yes | board file sets 160 MHz, 48 MHz and 32768 Hz `clock-frequency` values and enables the SYSPLL; the measured clock was not checked |
| UART | 8 UNICOMM UART nodes | console on UNICOMM12 (PA10 and PA11), 115200, runs |
| GPIO | ports A, B, C | runs: LEDs red PC26, green PC27, blue PA2; buttons S1 PA18 and S2 PC17 |
| CRC | yes | enabled; sample verified |
| Watchdog (`wdt0`) and independent watchdog (`ti,mspm0-iwdt`) | yes | `wdt0` enabled in the board file; not run here |
| RTC | yes | enabled; not run here |
| Voltage reference | yes | enabled on PA23; not run here |
| Power states | listed (run, stop, two standby) | enabled state not checked; not run here |
| ADC, PWM, timer and counter, DAC, SPI, I2C, DMA | no node found in the SoC file | `counter/alarm` fails to compile on both trees and `adc_dt` on both (`logs/adc-450-error.txt`); `fade_led` compiles; the board file has no `pwm` entry |
| In 4.5.0 | memory, flash node, 32 MHz core clock | no console, no GPIO, no LED, no clock setup |

CAN, AES, random number, comparator, op-amp and hardware info were not searched for.

**Where it stops.** The SoC file has no peripheral for counters, converters or buses, so `counter/alarm` fails at the devicetree check on both trees (`#error Unable to find a counter device node in devicetree`) and `adc_dt` on both (`#error "No suitable devicetree overlay specified"`, `logs/adc-450-error.txt` for 4.5.0). Only three driver samples besides CRC were tried. On 4.5.0 the board file stops one step earlier, at the console and the LEDs. For a board that prints, use `main` or the pull requests of the earlier experiment ([zephyr-drivers/m33](../../portability/zephyr-drivers/m33/README.md)).

**Restore.** The program the board held before was written back through CCStudio scripting (erase of main flash only, then a 45.7 s load) and read back (4.5 s); `logs/restore.txt` shows both. The SHA-256 of that main-flash read-back equals the SHA-256 of `main-flash.bin` in the backup made before the first write (1 MB each, `cmp` shows no difference; `logs/restore-compare.txt`). The backup was made with `tools/frl/frl.py backup` and is kept outside the repository.

**Run details.** One synchronization run on `main` failed because the capture began with the last line of the previous run. The check now starts the capture at the first boot banner, and all four apps were run again with it. Every kept log uses the new check.

**Not measured.** Clock accuracy against the host, `west flash`, run current, the watchdog, RTC and power states, the idle instruction, and a look at the LED by eye.

**Ask.** If you have run a Zephyr sample on this board that uses a block listed above as "no node", say which commit and how you added the node.
