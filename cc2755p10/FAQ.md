# What goes wrong with the TI LP-EM-CC2755P10 LaunchPad development kit on a Mac, and how do you fix it?

Problems with the LP-EM-CC2755P10 (CC2755P10 chip: Arm Cortex-M33, 96 MHz, 1 MB flash, 162 kB RAM) from a Mac terminal. 1 kB = 1,024 bytes. Terms: [docs/vocab.md](../docs/vocab.md).

**What caused it**, one tag per answer:

| Tag | Meaning |
|---|---|
| Our mistake | Something was done wrong in the run. Listed so you do not repeat it |
| Setup or handling | How the hardware was plugged in or set up |
| Tool or docs | A TI tool bug, a missing tool, or a missing or wrong instruction |
| Chip limit | The silicon cannot do it |
| Unknown | Not found |

## Connecting and flashing

### The board is plugged in and nothing happens. Where is the USB port?

There is none: plug the board onto an LP-XDS110ET or LP-XDS110 debugger and plug the debugger into the Mac, with the debugger's TGT VDD jumper on XDS. TI's tool page says the debugger is "sold separately and required"; the board has no USB port and no power input of its own, so on the EXT setting it stays dark. TI published the board's user guide, SLVUE03, in August 2026 (found 2026-10-08).

### If the debugger says Error -2001 or "Unable to authenticate with Secure Debug Manager", what do you do?

If the line before the error says `Debug is not allowed based on`, the chip was erased and its configuration areas are blank: program it over SACI, which recovered this board in under a minute (run `recovery/saci_program.js` with `check`, then with `write`). If that line says debug authentication is not required and no erase ran, the areas are still valid and no fix is recorded: resetting through the probe, connect under reset and a hub power cycle all failed, so unplug the probe's USB cable for ten seconds (not yet tried on this board) and read the boot status afterward (`docs/remote-board-recovery.md` says how). Do not run a chip erase to "reset" the chip. A CC27xx chip only opens its debug port when both of its configuration areas are valid: CCFG at 0x4E020000 and SCFG at 0x4E040000 (TI's CC27xx technical reference manual SWCU195A, section 9.1.3). Seen with UniFlash 9.6.0 (DSLite) and CCStudio 21.0.1 on macOS, 2026-10-09.

### Error -2001 right after a TI example ran on the LP-EM-CC2755P10, and the message says debug authentication is not required. How do you get the debugger back?

No fix is recorded for this case: a reset through the probe, connect under reset and a hub power cycle all failed, so the next thing to try is unplugging the probe's USB cable for ten seconds and reading the boot status after each step. Do not chip-erase. It appeared after the SDK's `zigbee/rf_test` example, before any erase; the authentication message was seen in that run but its log was not saved. On this board neither `xds110reset -a toggle -d 100 -s <probe serial>` nor connect under reset (`Error -615`, log not saved) nor a `uhubctl` power cycle of the probe's hub port brought it back, and later tests showed that hub cycle most likely does not cut the board's power. The cable unplug has not been tried on this board. How to read the boot status and power-cycle remotely: [docs/remote-board-recovery.md](../docs/remote-board-recovery.md).

### After a chip erase, every command on the LP-EM-CC2755P10 fails with "Debug is not allowed based on" and Error -2001. Is it bricked, and how do you get it back?

No. Program it over the chip's device management interface (SACI), which needs no debug connection, then use DSLite as usual. This board recovered this way on 2026-10-09 in under a minute of programming. The erase was a mistake in the run. A chip erase on a CC27xx clears the CCFG (0x4E020000) and SCFG (0x4E040000), and the debug port stays closed until both are valid again (TI's technical reference manual SWCU195A, section 9.1.3). DSLite, UniFlash's command-line tool, then stops in its connect script with `Debug is not allowed based on`, `Unable to authenticate with Secure Debug Manager!` and `Error -2001`, and has no other route in. The way back is TI's flow in SWCU195A section 9.2.4.1, "Initial Programming of a New Device": over SACI, program main flash, the SCFG and the CCFG, then reset. [cc2755p10/recovery/saci_program.js](recovery/saci_program.js) does it with the XDS110 probe and CCStudio's scripting runner (`ccs/scripting/run.sh`). Run it with `check` first: it writes nothing and confirms that the chip answers and that the CCFG and the first 8 kB of flash are blank. Then run it with `write`, giving TI's SDK `drivers/empty` blink (`.hex`), a CCFG and an SCFG. It programs the blink, the SCFG and the CCFG, checks each by CRC, and resets. It refuses a CCFG or SCFG that closes debugging, forbids any permission, or sets keys or secure boot. It skips the chip erase that the TRM's flow starts with: on an already erased chip that erase would also remove the HSM firmware, because with no valid CCFG nothing is retained (SWCU195A 9.3.2.3.1). After the reset the debug port was open (boot status 0xC2), and [restore.sh](restore.sh) put the shipped image back and read it back identical. The HSM firmware survived the erase: the boot ROM reports version 4.7.6 ([recovery/saci_info.js](recovery/saci_info.js) asks it, read-only). That is newer than the HSM image in the F3 SDK 9.21.00.36 (`CC2745R10_Q1_hsm_fw_v3.5.0.bin`), so do not program the SDK's file over it. SEGGER says its J-Link does the same recovery on connect; none was needed here.

## Building

### Why did building TI's Thread images use more than a gigabyte of disk?

TI's OpenThread build (ot-ti, thread-v1.4-ti-2.1) also writes each image as a raw `.bin` file, and that file runs from the start of flash to the configuration area at a high address, so each one is about 1.22 GB. Two images and their build folders took about 1 GB of a nearly full Mac disk on 2026-10-08. Flash the `.out` file instead, and delete the `.bin` files and the build folder once the images are copied; `cc2755p10/prebuild.sh` now does both.

### `west build --shield ti_bp_cc140xp` for `lp_em_cc2755p10` stops with "undefined node label 'boosterpack_spi'". Can the CC1407P radio run on this board?

Not run on a radio yet: build with no `--shield` and pass `-DEXTRA_DTC_OVERLAY_FILE=ports/cc1407p-zephyr/boards/lp_em_cc2755p10.overlay`. All four samples flashed and started with no radio fitted (2026-10-24), because with no radio connected TI's host driver waits forever in `TRX_Host_open` (see the question on a CC1407P host that prints nothing). TI's Zephyr fork (simplelink-zephyr v3.7.0-ti-1.00.01_ga) ships the radio's shield with a board fix-up for the LP-EM-CC2745R10-Q1 only, and the LP-EM-CC2755P10 board file defines `boosterpack_header` but not `boosterpack_spi`. The overlay declares the radio on SPI0 with the same pins as the CC2745 fix-up. With a cross-compile toolchain instead of the Zephyr SDK (the Intel Mac setup here), also add `-DTOOLCHAIN_HAS_NEWLIB=ON -DCONFIG_NEWLIB_LIBC=y`, because the samples need `strtok`, `sscanf` and `rand`. Four samples build this way; none has run on a radio. The hardware needs the red LED jumper off and one wire from the radio's pin 23 to pin 10. 2026-10-10.

### A program ported from the LP-EM-CC2340R5 runs but its serial console is silent. Why?

The GPIO driver index on the CC27xx is the DIO number, not the position in the SysConfig list. A copy that toggled "pin 0 and pin 1" for the LEDs set DIO1, the UART TX pin, to an input in its start-up code, so the CPU ran (SysTick ticked, the program polled the UART) and nothing came out. Use `CONFIG_GPIO_LED_0` (red, DIO16) and `CONFIG_GPIO_LED_1` (green, DIO12) from `ti_drivers_config.h`. Found with uLisp on 2026-11-09 by reading SysTick and the program counter over the probe; after the change the REPL answered at 115200 baud on the probe's first serial port.

### Can I run Arduino sketches or MicroPython through TI's Zephyr fork on this board?

Not as of 2026-11-09. Both were tried on the fork's `lp_em_cc2755p10` board (Zephyr 3.7.0, tag `v3.7.0-ti-1.00.01_ga`): the ArduinoCore-zephyr module failed with `'const struct device' has no member named 'ops'` and a blobs key the fork's schema rejects, and MicroPython v1.29.0 with `alloca.h: No such file or directory` (the build kept the minimal C library). The fork has no ADC driver for this chip. The errors are in `cc2755p10/bench/zephyr-fork/`. A Lisp prompt does run without Zephyr: `ports/ulisp/boards/cc2755p10/`.

### A CC1407P host (TI's Zephyr sample or this repo's plain-C one) prints nothing, or stops after its first line, on the LP-EM-CC2755P10. Why?

With no BP-CC1407P connected, TI's host driver waits forever: `TRX_Host_open` ends with `while(TRX_HOST_IS_PENDING(handle));` and has no timeout. On 2026-10-24 the plain-C host (`cc2755p10/host-cc1407p/`) printed `X45 start spi_open=1` and stayed in that call with no fault after one reset pulse, one SPI transfer and two timer one-shots. TI's rf_diagnostics sample printed `RF Diagnostics Example` and stopped; genfsk_tx, genfsk_rx and carrier_wave printed nothing, not even the Zephyr boot line (likely the waiting main thread starves the log thread; not confirmed with a debugger). If you see this, check the radio is on the header, the red LED jumper is off, and one wire joins BoosterPack pin 23 to pin 10; or put your own timeout around the open call.

### Do TI's TI Drivers examples for the LP-EM-CC2340R5 run on the LP-EM-CC2755P10 as they are?

Yes. All 33 shared F3 SDK examples, built with the LP-EM-CC2340R5 `.c` files in the LP-EM-CC2755P10 project, ran on 2026-10-24: 22 showed TI's documented behavior, 10 waited for hardware not on the bench (SD card, I2C sensor, second board, input signal). Only the `log` example uses 3,000,000 baud; every other UART example is at 115200.

### `frl identify --board cc2755p10` stops with `FRL-E099 FAILED: KeyError: 'deviceid'`. How do you identify the chip?

Use the probe form: `python3 tools/frl/frl.py identify --probe <serial>` printed `probe <serial> is attached to CC2755P105E0WRHAR` on 2026-10-25, while the `--board cc2755p10 --probe` form raised the KeyError. The failing step is this repo's identify route for the board name, not the chip.

### `./start.sh cc2755p10 blink` fails with "Unknown Property: FlashEraseSetting" or with "stayed at one level". What do you do?

The first is DSLite on this chip's loader: it has no `FlashEraseSetting` (that is the CC2340R5's), and erases by default while keeping the HSM sectors, so the route lists `RetainMainSectors=true` and no chip-erase line. The second is a sampling fault, not a dark LED: each DSLite read takes about 4 s, close to three periods of the 1.35 s default pattern, so back-to-back reads kept landing on one phase. Both are fixed in `tools/frl/lpf3.py` and `data/routes.json` (2026-11-02, three runs in a row passed, `data/results/cc2755p10.csv` row `blink_flash_repeat`). The route backs up main flash, CCFG and SCFG first and refuses an image with no SCFG (`FRL-E036`), because a chip erase clears the SCFG and the debug port stays closed without one.

### How fast can the CC2755P10 run a digital-power PID loop, and what changes from the CC2340R5 program?

Q15 holds 331 kHz and float 318 kHz at -O2 (338 and 329 at -O3), with the interrupt entered 128 CPU cycles after the PWM zero and the duty written 282 (Q15) or 294 (float) cycles after it. The CC2340R5 program ports with three changes: take both clocks from `portability/boards/boards.csv` (CPU 96 MHz, LGPT0 and ADC 48 MHz), use ADC pin DIO27_A1, and count the timer ratio over 50k CPU cycles. Build with SysConfig 1.28.0; 1.26.3 is gone and the build says `sysconfig_cli.sh: No such file or directory`. Details: rows `power_loop*` in `data/results/cc2755p10.csv`.

### How do I read the battery voltage on the LP-EM-CC2755P10 with nothing wired?

Add the ADC instance with the internal battery channel: `adc0.internalSignal = "Battery Channel";` in SysConfig. It samples VDDS/3 and read 1374 to 1375 counts at about 3.3 V (about 1365 expected). The app, unchanged, ran on TI Drivers + FreeRTOS: 12 lines at 115200 on the backchannel port ending in `1`, 1.004 to 1.005 s apart (checked 2026-10-25).

## Building C++ (ESPHome) with TI's Zigbee flags

### A C++ file stops with "`<cerrno>` tried including `<errno.h>` but didn't find libc++'s `<errno.h>`". What do you change?

Put TI's POSIX folder after the compiler's own headers for C++ files: `-idirafter` on the SDK's `source/ti/posix/ticlang` folder in place of `-I`. The SDK's Zigbee makefile lists that folder first, and its `errno.h` hides the one libc++ needs. Every SDK example is C, so the makefile never meets it. Used in `ports/esphome-ti/build.sh`.

### A C++ file stops with "cannot initialize return object of type 'char *' with an rvalue of type 'const char*'" in `strings.h`. What do you change?

Add `-U_INLINE` for C++ files. At `-Oz` TI Arm Clang 5.1.1 turns on its inline `index()` and `rindex()` in `strings.h`, which return `char *` from `strchr` and `strrchr`; in C++ those return `const char *`.

### Including `hw_fcfg.h` from C++ says "field has incomplete type 'serialRomBldrParam_t'". What do you change?

Read the chip's MAC address, reset and temperature from a C file and call it from C++. The driverlib header declares a struct inside a union inside another struct, which means something different in C++. Example: `ports/esphome-ti/components/cc27xx/shim/ti_glue.c`.

### The linker says "invalid option: --wrap=..." What do you use instead?

Nothing replaces it in TI's linker (`tiarmlnk`). If you only need the wrapped call for logging, drop the flag; if you need the hook, define the `__real_` names as stubs for the calls TI's libraries leave undefined. Both done in `ports/esphome-ti/`.

### A Zigbee image links but uses 14 kB more RAM than it should. Why?

Include `zb_mem_config_lprf3.h` in the file with your `main`. TI's `on_off_light.c` includes it, and it sets how big ZBOSS's tables are; without it they take the large default (47.6 kB of RAM instead of 33.6 kB in the ESPHome link test, 14 kB more).

### `esphome logs` shows nothing, though the board runs. What do you check?

`logger:` must be in the YAML, and the platform must pass ESPHome's build flags to the compiler. The first build here printed nothing: ESPHome sets the log level (`ESPHOME_LOG_LEVEL`) as a compiler flag, not in a header, and our platform did not pass the flag, so every log call was compiled out and the UART stayed silent, though a direct write to it worked. Use this folder's `ports/esphome-ti` from 2026-11-10 or later, open the probe's first serial port (`/dev/cu.usbmodem<probe serial>1`) at 115200 baud, and run `esphome logs <yaml> --device <port>` ([E319](../docs/experiments/2026-11-10-esphome-ti-logger.md)).

### `NotImplementedError` from `uart_selection` when `logger:` has a default `hardware_uart`. What do you do?

Leave `hardware_uart:` out of `logger:`. ESPHome's logger asks the platform which UARTs it has, and has no answer for a platform outside ESPHome's own tree, so it raised `NotImplementedError`. The platform in `ports/esphome-ti` now hooks that call: the log always goes to the backchannel UART, and a `hardware_uart:` choice is refused with a message ([E319](../docs/experiments/2026-11-10-esphome-ti-logger.md)).

### `esphome logs` prints "no compatible analyzer found for target platform cc27xx". Is that a problem?

No, the log still arrives. ESPHome tries to decode stack traces with a tool per known chip family and has none for `cc27xx`, so it says so. Seen once, observed, not saved ([E319](../docs/experiments/2026-11-10-esphome-ti-logger.md)).

### ESPHome says "This feature is only available on [esp32, esp8266, rp2, nrf52, host]" for `i2c:` or `spi:`. What do you do?

For `i2c:`, use this folder's ESPHome platform from 2026-11-10 or later; it lets its names through that check. `i2c:` then builds, but no I2C device reading has been checked on this board. `spi:` and `uart:` are not supported yet, and `spi:` has no nrf52 entry to follow ([E321](../docs/experiments/2026-11-10-esphome-ti-buses.md)).

### SysConfig says "CONFIG_GPIO_RLED ... Resource conflict. DIO16 is currently in use by CONFIG_FRL_PWM_0". What do you change?

Nothing in the YAML: the platform drops TI's LED or button GPIO instance when a driver takes that pin. If you wrote your own SysConfig file, remove the `LED_R` instance and define `CONFIG_GPIO_RLED` as the DIO number; the GPIO driver indexes by DIO.

### The compiler says "static assertion failed ... is_iec559" in light_color_values.h. What do you change?

Build with this folder's platform, which removes that assertion in the build copy. TI Arm Clang's C++ library reports `numeric_limits<float>::is_iec559` as false although the chip does single-precision IEEE 754; any ESPHome `light` fails the check otherwise.

### SysConfig says "DIO21 is not a pin name" for an ADC pin on the CC2755P10. What do you write?

The name with its analog suffix, `DIO21_A4`. The platform does this from its pin table; write `DIO21` in the YAML.

### What does `ti_adc` read on a CC2755P10 pin with nothing connected?

About 1 to 1.8 V, drifting (DIO21 and DIO22 open, observed 2026-11-10, not saved). The suspected cause is a floating input, which was not proven: no jumper to 3V3 or GND was tried, and ADC accuracy was not tested ([E321](../docs/experiments/2026-11-10-esphome-ti-buses.md)).

### `NotImplementedError` from `esphome/components/uart/__init__.py` when the YAML has `uart:`

ESPHome 2026.9.1 has no TI backend. Use the `ports/esphome-ti-uart` files and list `cc27xx:` before `logger:` (`ports/esphome-ti-uart/EXPECTATION.txt`, section 1).

### `... is not the file ... was written for. Found ESPHome X ...; expected ESPHome 2026.9.1`

The patch accepts only that ESPHome's `uart/__init__.py`. Install 2026.9.1 or check the new file against the patch (`ports/esphome-ti-uart/logs/test-run1.txt`, `test_real_file_with_one_changed_byte_is_refused`).

### An empty program built with `-fsanitize=address` does not exit on the Mac

Use UBSan only. Log: `ports/esphome-ti-uart/logs/asan-empty-program.txt`.

## Running ST's HAL code on this board

The layer is `portability/shim/stm32hal_on_tidrivers/` (README and PERIPHERALS-cc2755p10.md there). Logs below are in its `logs/cc2755p10/`.

### The chip never goes to standby after I opened the UART and read from it. Why?

An enabled UART2 receiver holds the Power driver's disallow-standby constraint, and `UART2_read` leaves the receiver on. The constraint mask read 0xa (bit 1 is disallow-standby) with the UART open and 0x8 with it closed, and an idle 1000 ms delay then had 2 to 3 standby entries (`selftest-standby-diagnosis.log`). The layer now turns the receiver on only while a receive is pending, and an idle 1000 ms delay entered standby 2 or 3 times (`selftest-run1.log` to `-run3.log`, T19). Bytes sent with no receive pending are lost; `-DFR_UART_KEEP_RX` keeps the receiver on and gives up standby. An open ADC handle holds the same constraint, so the layer opens, converts and closes.
### `SPI_open` returns NULL on the LP-EM-CC2755P10 and `HAL_SPI_Init` returns `HAL_ERROR`. What is missing?

`SPI_init()` must run before `SPI_open()`; `Board_init()` does not call it (the I2C and UART2 opens worked without their init calls here, SPI did not). The first self-test with the call missing printed `T8 spi.loopback FAIL init 1` (`selftest-spi-init-and-pwm-pin.log`).
### A PWM pin read with `GPIO_read` always shows 0. How do I check the period?

While DIO16 is muxed to the LGPT3 timer the GPIO input register reads 0, so sampling the pin sees no edge (the first test run: `T13 pwm.period SKIP`, `selftest-spi-init-and-pwm-pin.log` shows the version with registers). Read the timer's target and channel 0 compare registers instead (`LGPT_O_TGT` and `LGPT_O_C0CC` at `LGPT3_BASE`): 47,999 counts at 48 MHz is 1000 us and 11,999 is 24.9 percent (`selftest-run1.log`, T13).
### `HAL_GetTick` returned 0 for ever although `HAL_Delay` worked. What did the first version get wrong?

It multiplied `ClockP_getSystemTicks()` by `ClockP_getSystemTickPeriod() / 1000`, which printed `tick=0` on every line (`smoke-tick-zero.log`). The layer now reads `ClockP_getSystemTicks64()` and scales by the period in 64 bits, so it neither truncates nor wraps at 12 hours; 1000 ticks counted 95.91 to 96.00 million CPU cycles (T1, 23 boots in the three logs).
### `printf` prints nothing, or stops after the literal text, in an ST program. Why?

TI's C library sends `printf` through its own stream and `write()`, not through `fputc`, and its stdout buffer needs a heap the FreeRTOS heap is not. The first build printed nothing at all for `printf("... %d")` (`printf-before-write-hook.log`). The layer now defines `write()` for stdout and stderr and makes stdout unbuffered; all four forms (literal, `%u`, `%s`, `putchar`) print (`printf-after-write-hook.log`). A program's own `fputc` or `__io_putchar` still wins.
### A `printf` inside a time-base callback hangs the callback. What do you do?

Time-base callbacks run in the FreeRTOS timer task, and a blocking UART write from that task never finishes: the driver's completion needs that task. The first `TIM_TimeBase` run printed no toggle lines for 20 s (`timer-callback-print-hang.log`). The layer now copies console output made from the timer task or an interrupt into a 512-byte ring that the UART write callback drains (`timer-callback-print-fixed.log`, then `st_tim_timebase-run1.log` to `-run3.log`). Output past 512 queued bytes is dropped. Do not call `HAL_UART_Transmit` itself from a callback.
### Linking one of ST's example folders stops with "symbol SysTick_Handler redefined" (and PendSV_Handler, SVC_Handler). What do you do?

ST's `*_it.c` defines the three handlers FreeRTOS owns on this chip. The layer's `build.sh` renames them in ST's files (`-DSysTick_Handler=st_SysTick_Handler` and the same for the other two), so the ST sources stay unchanged; the 1 ms tick comes from FreeRTOS, so ST's SysTick path is not used. ST's `stm32g0xx_hal_msp.c` also defines `HAL_CRC_MspInit`, which the shared layer defines too: leave that one file out of the build (`EXCLUDE`).
### `frl flash` said `FRL-E033 FAILED: DSLite could not write the board` on the LP-EM-CC2755P10. Is the board in an unknown state?

No: DSLite refused its first write and nothing had been written, so the board still holds the image it had; flash again, because the failure is intermittent.

`frl` already repeats a first write that fails this way: `tools/frl/lpf3.py` retries up to 4 times after the first attempt (5 attempts in all) and raises `FRL-E033` only when all of them fail, or when a write fails after its first bytes. Do not chip-erase or restore for this error. DSLite's output (the `dslite` field of `frl --json flash`) reads `PT_LOAD[0]: 0 of 204 at 0x0`, then `error: SEC_AP: Trouble Writing Memory Block at 0x0 on Page 0 of Length 0x1: (Error -2130 @ 0x0) Unable to access device memory`, then `Load failed`. After the failure `frl verify-image` said the flash held exactly the image, and the board kept running it.

On 2026-12-08, 35 of 96 flashes of this board (one probe, no wires) failed this way, and every one was followed by a good flash of the same image on a later try, at most 4 tries in a row (logs in `portability/shim/stm32hal_on_tidrivers/logs/cc2755p10/`). The failure did not depend on the console port being open or on the image's contents. `xds110reset -a toggle -d 100` before the flash did not help (2 of 2 failed). The cause inside DSLite or the chip was not found.
### Which serial port is the backchannel for this board on an LP-XDS110?

For the probe used here the first of the two ports (`/dev/cu.usbmodem<serial>1`) carried the board's UART at 115200 and the second printed nothing (`smoke-tick-zero.log` was captured on the first). Capture both for ten seconds before assuming the program is silent.
### The temperature channel reads 12 C in a room near 22 C. Is the conversion wrong?

No. The layer's arithmetic is right and the number is TI's: the chip has one temperature sensor, the battery monitor, and it reads low. ST's `ADC_CHANNEL_TEMPSENSOR` returns the TI Drivers `Temperature_getTemperature()` scaled to ST's F4 curve (0.76 V at 25 C, 2.5 mV per degree), so 12 C is 902 counts and ST's formula gives 12 C back; that is one reading, not two. The register before TI's correction (`PMUD_TEMP`, 2 fraction bits) read 16.25 to 18.00 C in 67 samples over 3 logs (mean 17.2 C), and the driver's correction (1.0435 x raw - 6.72) turned that into 10 to 12 C (`tempdiag-run1.log` to `-run3.log`, hand decode and the layer's `fr_temp_raw_q()` agree). The house sensors read 71 F (21.7 C) that evening, and a running die is not colder than its room: the sensor sits about 4 C below the room before the correction and about 10 C below after it. TI's own model (raw = 0.958 x real + 6.44) would put a 22 C die at about 27.5 C raw. The FCFG word for a per-device trim, `batMonTempSenseDelta125`, reads 0 on this chip, and the SDK driver never reads it; nothing else on the chip measures temperature (the ADC has no temperature input). The CC2340R5 shows the same pattern. So treat the value as relative, about 10 C low here. Self-test T11 keeps its 15 to 45 C window and fails with the raw value printed beside the driver value (`selftest-postfix-run1.log` to `-run3.log`); the window was not widened because 15 C is already 6.7 C under the room. The cause, in TI's sensor trim or its driver, was not found.

### I get `redefinition of 'ZephyrPreferences'` when compiling ESPHome for a TI board. Why?

Include the shim headers from the build folder, once. While adding saved settings, the platform's `preferences.h` and `preference_backend.h` were reached by two include paths, so the class was defined twice. The error text and the fix were observed 2026-11-10, not saved ([E322](../docs/experiments/2026-11-10-esphome-ti-saved-settings.md)).

### My ESPHome setting resets to its default after a reset. What is missing?

Ask ESPHome to restore it. A `globals:` entry needs `restore_value: yes`, and a switch or output needs a `restore_mode` that restores (`RESTORE_DEFAULT_OFF`, not `ALWAYS_OFF`). The test YAMLs in `ports/esphome-ti/` with `restore_mode: ALWAYS_OFF` start off every boot by design. With the right keys, a counter read 1, 2, 3, 4 over three software resets on this board and on the CC2340R5 (results rows `persist_survives_reset`; the console output was not saved: observed 2026-11-10, not saved). Only software resets were tried ([E322](../docs/experiments/2026-11-10-esphome-ti-saved-settings.md)).

### Does `esphome upload` erase the saved settings and the Zigbee network state?

Expect the saved settings to start empty after an upload. `upload_program` runs DSLite with `-e` (`components/cc27xx/ti_build.py`), which asks for a flash erase; whether that covers the settings region at 0xE4000, and what happens to ZBOSS's NVRAM area (Zigbee network state), was not tested. Rejoin the network after an upload if the device does not come back ([E322](../docs/experiments/2026-11-10-esphome-ti-saved-settings.md)).

### How do you write a pin in an ESPHome YAML for the LP-EM-CC2755P10?

Write the DIO number: `pin: DIO16` or `pin: 16`. The nRF-style `P0.16` also works. Anything else gives `Invalid pin: <value> (write the DIO number, for example DIO16)`, and a full pin schema (with `inverted` or `mode`) gives "This variable only supports pin numbers, not full pin schemas (with inverted and mode)." Source: `components/cc27xx/platform_factory.py` ([E320](../docs/experiments/2026-11-10-esphome-ti-pins.md)).

### ESPHome says "DIOn does not exist on the board". What does the board name mean?

It is the `board:` value in your YAML, `LP_EM_CC2755P10` here. The full text is `DIO<n> does not exist on LP_EM_CC2755P10; the chip has DIO0, DIO1, ...` followed by the list of real DIOs. Pick one from the list ([E320](../docs/experiments/2026-11-10-esphome-ti-pins.md)).

### ESPHome says a DIO "cannot be used as a GPIO here". Why?

The pin is the debug port or the 32 kHz crystal. The text is `DIO<n> is the SWD (debug) on LP_EM_CC2755P10 and cannot be used as a GPIO here` (DIO9, DIO10) or `... is the 32 kHz crystal pad on LP_EM_CC2755P10 ...` (DIO23, DIO24). Using SWD pins would cut the debugger ([E320](../docs/experiments/2026-11-10-esphome-ti-pins.md)).

### Why does DIO16 read 0 with a pull-up on the LP-EM-CC2755P10?

DIO16 is the red LED. In the 19-pin self test it read 0 with the pull-up where the other pins read 1; the LED likely loads the pin. The test did not remove the LED to confirm, and its console output was read live and not saved ([E320](../docs/experiments/2026-11-10-esphome-ti-pins.md)).

### Why does DIO19 read 1 on the LP-EM-CC2755P10 with a pull-down?

DIO19 is the SPI flash chip select (BoosterPack header pin 38). It read 1 with the pull-down in the self test, where the other pins read 0; the flash likely holds its chip select high. Not isolated, output not saved ([E320](../docs/experiments/2026-11-10-esphome-ti-pins.md)).

### ESPHome stops with `KeyError: 'use_interrupt'` on a binary_sensor. What is missing?

Nothing in your YAML. ESPHome's per-platform defaults have no entry for the `cc27xx` and `cc23xx` names, so `binary_sensor: gpio` raised `KeyError: 'use_interrupt'`. The platform now defaults it to false (GPIO interrupts are not wired up, so the sensor polls in ESPHome's loop). If you see it, the platform component is not loaded ([E320](../docs/experiments/2026-11-10-esphome-ti-pins.md)).

## Mistakes to avoid

- A chip erase on a CC27xx to clear a connect error closed the debug port until a full image was programmed over SACI (the entries above). On a CC27xx, never erase to reset; reset with the probe and replug.
- The first restore script put back main flash and the CCFG but not the SCFG. Its one run after the erase stopped at the connect, before erasing; had it run on a working chip, its erase would have left the chip locked. A CC27xx backup and restore must cover main flash, CCFG and SCFG; `cc2755p10/restore.sh` now adds an SCFG and restored this board on 2026-10-09.

## ST HAL code on this board

Layer: [portability/shim/stm32hal_on_tidrivers/README.md](../portability/shim/stm32hal_on_tidrivers/README.md). The temperature question is above.

### `HAL_DMA_Start` returns `HAL_ERROR` and `ErrorCode` reads 0x100. What did I ask for?

Ask for a memory-to-memory copy only. The layer's `HAL_DMA_Start` is a CPU copy: both addresses incrementing, normal mode, the same unit size on both sides, addresses aligned to that size. A peripheral direction, a fixed address, circular mode or mixed sizes returns `HAL_ERROR` with ErrorCode 0x100 and moves nothing. The TI Drivers move their own peripheral data with their own DMA. The shape check is in `tidrv_checks.h` and runs in `test/run_host_checks.sh`; self-test row T22 passes in 3 of 3 logs after the fixes and failed on the layer before them (1 log).

### `HAL_WWDG_Init` returns `HAL_ERROR` and I cannot stop the watchdog. Why?

Fix the arguments and call it again. The prescaler is decoded as ST encodes it (exponent in bits 9:7). An invalid prescaler, or a window below the counter (closed window, not built), returns `HAL_ERROR` before the watchdog starts. Once a watchdog is running it cannot be stopped, so check the arguments first. Self-test row T24 (WWDG arguments) passes in 3 of 3 logs after the fixes.

### `HAL_FLASHEx_Erase` or `HAL_FLASH_Program` returns `HAL_ERROR`. What are the rules?

Unlock first, stay inside the 16 kB region, and erase by page. `HAL_FLASH_*` works on a 16 kB region of non-volatile storage (NVS); ST's 0x08000000 addresses wrap into it and other addresses return `HAL_ERROR`. The flash is locked until `HAL_FLASH_Unlock`, and program and erase return `HAL_ERROR` while it is locked again. A page erase must be of type `FLASH_TYPEERASE_PAGES`, with `NbPages` of 1 or more, and its pages must fit in the region; anything else returns `HAL_ERROR` before a sector is touched. The first version erased sector 0 and returned `HAL_OK` for such a call; self-test row T21 failed on that layer and passes after the fix (3 of 3 logs).

## OpenOCD

### OpenOCD prints `Cortex-M CPUID: 0x0 is unrecognized` and `Examination failed` at start

It followed a session that left the chip in SACI (3 of 3 starts). Run `reset run` at the end of each session; with a clean start the core is detected as Cortex-M33 r1p0 (`ports/openocd-cc27xx-cc2755p10/logs/j2-after-saci-immediate.txt`, `ports/openocd-cc27xx-cc2755p10/logs/ocd-readonly-session.log`).

### One OpenOCD start printed `Error connecting DP: cannot read IDR`

Cause not known. It was seen once and the next start worked (`ports/openocd-cc27xx-cc2755p10/logs/j2-blank-0xE6800.txt`, `ports/openocd-cc27xx-cc2755p10/logs/j2-blank-0xE6800-try2.txt`).

### `cc23xx saci_verify` says `BLANK_CHECK_FAILED`

The sector is not blank. A blank sector (0xE6800) answered SUCCESS in 2 of 2 runs and a non-blank one (0x800) answered BLANK_CHECK_FAILED (`ports/openocd-cc27xx-cc2755p10/logs/j2-blank-0xE6800-try3.txt`, `ports/openocd-cc27xx-cc2755p10/logs/j2-blank-0x800-nonblank.txt`).

### Does this board read back, and does a flash need a chip erase?

Main flash, CCFG and SCFG read back twice identical with DSLite (`ports/openocd-cc27xx-cc2755p10/logs/frl-backup.raw`). The OpenOCD route sends no chip erase. The DSLite restore did a chip erase, which clears CCFG and SCFG, and wrote both back; their hashes matched (`ports/openocd-cc27xx-cc2755p10/logs/frl-restore.raw`).

### DSLite gives `Error -615` right after an OpenOCD session on the LP-EM-CC2755P10. How do I avoid it?

End the OpenOCD session with `cc23xx dormant` before `shutdown`, as this repo's target files do. OpenOCD leaves the debug port in JTAG state when it exits, and this chip starts with the port dormant. In one run, after a script ended in an error, the hook evidently did not take effect: DSLite then gave -615, and the next OpenOCD run connected by itself (`ports/openocd-cc23xx/README.md`, `docs/research/forum-queue/evidence/2026-12-31-cc2755-flash/how.md`).

### A long `flash read_bank` fails with `CMSIS-DAP command mismatch`. What now?

Read back with DSLite instead. A 928 kB `flash read_bank` failed twice with that message on 2026-12-31, after working 3 of 3 times on 2026-12-14; the cause is not known. The same message ended one binary compare after a checksum had already mismatched (`docs/research/forum-queue/evidence/2026-12-31-cc2755-flash/how.md`).

### OpenOCD said `error writing to flash at address 0x00000000` once, with no driver message. Is the chip damaged?

Run the script again. It happened once, the second try worked, and the cause is not known. All five write cycles of that day ended verified (`docs/research/forum-queue/evidence/2026-12-31-cc2755-flash/how.md`).

## Bluetooth media remote (built, not run)

### Does the CC2340R5 HID media remote build here?

Yes, at 204.4 kB of flash and 81.0 kB of RAM. The example patch's makefile hunk fails on this example and `build.sh` adds two make rules by hand. The image was not flashed (`ports/ble-hid-remote-cc2755p10/logs/size.txt`, `ports/ble-hid-remote-cc2755p10/build.sh`).

### Does the CC2340R5 image's CCFG match this board's?

No. 128 bytes differ from the board's backup, the first at 0x750; the SCFG is identical. The example's SysConfig defaults may set the CCFG user record. The image was not flashed (`ports/ble-hid-remote-cc2755p10/logs/ccfg-compare.txt`).

### Does `preflight_image.py` pass the image?

It warns twice that the image writes the configuration regions at 0x4e020000 and 0x4e040000. Not investigated (`ports/ble-hid-remote-cc2755p10/logs/preflight.txt`).

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-31. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- Error -2001 or -615 after TI's zigbee/rf_test example, cause unknown (`cc2755p10/FAQ.md`, `docs/remote-board-recovery.md`, 2026-10-09)
- A chip erase closes the debug port: Debug is not allowed based on, Error -2001, until main flash, CCFG and SCFG are programmed again (`cc2755p10/FAQ.md`, `docs/remote-board-recovery.md`, 2026-10-09)
- A GCC ot-ti Thread image leaves the CCFG and SCFG checksums at 0, so the port stays closed (`cc2755p10/AGENTS.md`)
- SACI blank-check commands aimed at the HSM area time out and leave boot status 0x3F (`docs/remote-board-recovery.md`, 2026-10-09)
- frl flash fails intermittently with FRL-E033 (DSLite -2130 on its first write at 0x0, "PT_LOAD[0]: 0 of"); nothing is written and repeating the flash works (35 of 96 flashes failed that day); cause not found (`cc2755p10/FAQ.md`, `cc2755p10/AGENTS.md`, 2026-12-08)
- DSLite gives -615 after an OpenOCD script that ended in an error, because the debug port was left in JTAG state (`docs/research/forum-queue/evidence/2026-12-31-cc2755-flash/how.md`, 2026-12-31)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| tools/recovery/cc2x_status.js: read the boot status (reads only), before and after each step | remote | proven | `tools/recovery/cc2x_status.js`, `docs/remote-board-recovery.md`, 2026-10-09 |
| xds110reset -a toggle -d 100 (took boot status 0x3F to 0xBA once) | remote | proven | `docs/remote-board-recovery.md`, 2026-10-09 |
| SACI programming: recovery/saci_program.js check, then write (blink hex, CCFG, SCFG); skip the chip erase on a blank chip (for the erase lockout, under a minute; HSM firmware 4.7.6 was intact) | remote | proven | `cc2755p10/recovery/saci_program.js`, `docs/remote-board-recovery.md`, 2026-10-09 |
| Repeat the same frl flash (tools/frl retries up to 4 times, 5 attempts in all, then raises FRL-E033) (nothing was written by the failed attempt; the next attempt succeeded) | remote | proven | `cc2755p10/FAQ.md`, `tools/frl/lpf3.py`, 2026-12-08 |
| Run one more OpenOCD session that ends cleanly (the target files run cc23xx dormant before shutdown) (the next OpenOCD run connected by itself) | remote | proven | `docs/research/forum-queue/evidence/2026-12-31-cc2755-flash/how.md`, 2026-12-31 |

<details>
<summary>Also tried, did not work (3)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| xds110reset -a toggle -d 100 (after zigbee/rf_test) | remote | failed | `docs/remote-board-recovery.md`, `cc2755p10/FAQ.md`, 2026-10-09 |
| uhubctl power cycle of the probe's hub port, 5 s (the board most likely kept power) | remote | failed | `docs/remote-board-recovery.md`, 2026-10-09 |
| Connect under reset (Error -615, one try) | remote | failed | `docs/remote-board-recovery.md`, 2026-10-09 |

</details>

USB hub ports recorded for this board:

- The probe's hub port power cut not checked, 2026-10-09. A 5 s cycle left the chip at boot status 0x3F, so the board most likely kept power.

Restore: cc2755p10/recovery/saci_program.js; cc2755p10/restore.sh builds the image (not run since the SCFG was added). Regions: main flash, CCFG 0x4E020000 (2 kB), SCFG 0x4E040000 (1 kB); HSM firmware through UniFlash if missing (not the SDK's 3.5.0 file). (`cc2755p10/restore.sh`, `docs/remote-board-recovery.md`)

<!-- recovery:end -->
