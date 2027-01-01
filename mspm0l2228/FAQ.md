# TI LP-MSPM0L2228 LaunchPad on a Mac: errors and fixes

Terms: [docs/vocab.md](../docs/vocab.md). 1 kB = 1,024 bytes. Measured on the board, 2026-11-09.

## Connecting and flashing

### DSLite says a firmware update is required for the XDS110 probe. What now?

The board shipped on probe firmware 3.0.0.28, and DSLite stops with `A firmware update is required for the XDS110 probe`. Run `/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xdsdfu -e` to see the firmware, then write 3.0.0.43 with `xdsdfu` (keep the serial number; CCStudio's folder holds the image). After that DSLite connected and read the chip.

### Can the MSPM0L2228 be flashed with OpenOCD from a Mac?

Yes. xPack OpenOCD 0.12.0-7 with `interface/xds110.cfg` and `target/ti_mspm0.cfg` wrote and read back the blink image in 20.6 s; DSLite writes the same image in 4.2 s. `mdw 0x41c40004 2` returned `1bb9f02f 803c2c38`. OpenOCD's part table does not list the MSPM0L2228, yet it flashes it. The one-command script (`./start.sh mspm0l2228 blink`) uses this path. `data/results/mspm0l2228.csv`, tests `blink_flash` and `time_to_blink`.

### How do I read pins or RAM from a running image?

`DSLite memory -c <ccxml> -r <address>,<words> -o out.bin` reads without resetting the chip, and `mspm0l2228/bench/dsread.sh <address> <words>` prints the words. One read takes about 2 s because DSLite starts each time, so a half-period of a second or less cannot be timed this way; the output registers (GPIOA 0x400A1280, GPIOB 0x400A3280) only showed that they change.

## Building

### The build script says `sysconfig_1.26.3/sysconfig_cli.sh: No such file or directory`.

The script named SysConfig 1.26.3, and this Mac has 1.27.0 and 1.28.0. `python3 tools/frl/toolenv.py mspm0` prints the SysConfig in use; `mspm0l2228/bench/coremark/build.sh` reads it from there. CoreMark and the timing test were built with SysConfig 1.28.0.

### Two AES examples and two bsl examples fail with `symbol "interruptVectors" redefined`.

`aesadv_cmac_256_enc_dec`, `aesadv_gcm_128_enc_dec`, `bsl_software_invoke_app_demo_i2c` and `bsl_software_invoke_app_demo_uart` stop at the link step with `error: symbol "interruptVectors" redefined: first defined in ...` under TI Arm Clang 5.1.1.LTS. Not fixed; the other 172 of the 178 examples with a makefile build.

### The two kernel examples fail with `unknown argument: '-i/freertos_builds_LP_MSPM0L2228_release_ticlang/Debug'`.

`kernel/blink_led` and `kernel/posix_demo` (FreeRTOS) stop with `tiarmclang: error: unknown argument: '-i/freertos_builds_LP_MSPM0L2228_release_ticlang/Debug'`. The sweep builder does not handle their makefile; not fixed.

### On macOS, `sed -i` prints `extra characters at the end of g command`.

macOS `sed` needs an empty backup suffix: `sed -i '' 's/#define DELAY (16000000)/#define DELAY (4000000)/' gpio_toggle_output.c`. The first rebuild after the failed edit rebuilt the old delay.

### I changed a string in the example, rebuilt, and the board still prints the old text.

Seen with the UART console example: the first `make` ran, the edit followed, and a second `make` and `make clean` left the old image in place, so the board kept printing "==== MSPM0 Console Test ====". Edit the copied source before the first build, in a fresh copy, then run `make` once (`mspm0l2228/bench/builds/build.sh msg` does it in that order). Check the change by reading the console after the flash, not by the file's contents.

### A Python serial script says `No module named 'serial'`, and `stty -f` then `cat` prints junk.

The Mac's Python has no pyserial, and a baud set with `stty -f` reverts when stty closes the port. Open the port yourself with `termios` and the `IOSSIOSPEED` ioctl (0x80045402) and keep it open for the whole run; `mspm0l2228/bench/builds/msg_run.py` opens the console before the flash so the first line is not missed.

### On macOS, `paste -sd' '` with no file prints `usage: paste`.

BSD `paste` needs `-` to read standard input. Write `paste -sd' ' -`.

## The LEDs

### The blue LED does not blink on the LP-MSPM0L2228.

TI's `gpio_toggle_output` drives PA23 for blue, and the red LED PB10 and green PB9 blink as expected. The silkscreen on this Rev. A board labels the RGB jumpers PB9 (green), PB10 (red) and PA16 (blue), so blue is PA16 here. TI's user guide and the example describe PA23, which is a Rev E board; E2E thread 1497347 reports the same difference. Read the revision off the silkscreen and, on a Rev. A board, change the blue pin in the example's `.syscfg` to PA16. That change was not tried here.

### After restoring the shipped demo the red LED blinks, not the green one.

The pin read after the restore showed PA0 toggling on 4 of 4 reads; PA0 is the red LED LED3. TI's example README text names the green RGB pin. The README text and the shipped image may not match; the LEDs were not filmed, so only the pin read is recorded. `data/results/mspm0l2228.csv`, test `backup_restore`.

### An I2C call on an empty bus never reports a no-acknowledge on the LP-MSPM0L2228.

`HAL_I2C_Master_Transmit` to an address nobody answers returns `HAL_TIMEOUT` after the call's whole timeout (101 ms for 100), where the LP-MSPM0G3519 returns `HAL_ERROR` in under 1 ms. Read back after a failed start: the controller status reads busy and the raw interrupt status shows no no-acknowledge flag. Ruled out: the pin map (PB2 is PINCM15 and PB3 PINCM16 in the board's table, and the layer muxes those). A call with `HAL_MAX_DELAY` on such a bus would not return, so the robustness pass skips that call here (row K6b) and the busy-system image calls with a 20 ms timeout. Do: give every I2C call on this board a finite timeout, and check the pads with a scope before trusting an I2C result (`logs/mspm0l2228/kick-run1.log`, rows K6b and B6).

## STM32 layer traps

### A PWM pad reads flat through the GPIO data-in. Is the output missing?

No: measure it through a capture channel of the same timer. While a timer drove the pad, the port's data-in read 0 in 30,000 reads on each of PA21, PA1 and PA23, though the same pads read right as plain GPIO. A spare capture channel of the same timer saw 1,000 to 1,001 Hz at 24.9 and 74.9 percent and 4,004 to 4,005 Hz at 39.9 percent, and the route check passed 14 of 15 in 3 runs (C15 skips: that timer has no fourth compare channel). The cause of the flat data-in is not known. Capture shows edges and timing, not voltage. `portability/shim/stm32hal_on_mspm0/port/TIMERS-ADC-ROUTES.md`.

### The temperature sensor reads 3,000 to 3,700 counts instead of about 830. Why?

The layer was reading ADC channel 11; this part's sensor is channel 29. SysConfig's device data for the MSPM0L222x gives the channel. The layer now takes it from `FR_ADC_TEMP_CH`, and the sensor reads 825 to 827 counts (route check C13, VREFBUF check V3: 8 of 8 in 3 runs). Before the fix the VREFBUF check failed V3 and V4 in 20 of 22 rounds.

### ST's `HAL_I2C_GetError` reads 0 after a NACK on the LP-MSPM0L2228, and the call returned `HAL_TIMEOUT`

 On this board with no pull-ups on the bus, the layer's self-test check T8 saw a NACK come back as `HAL_TIMEOUT` with `HAL_I2C_GetError` equal to 0, where ST gives `HAL_ERROR` and `HAL_I2C_ERROR_AF` (4). The cause was not looked at. The check now requires error 4 only when the status is `HAL_ERROR`, and the kick run passed (selftest 23 PASS, 0 FAIL, 1 SKIP). If you see this, give every call a finite timeout and treat `HAL_TIMEOUT` on an empty bus as a possible NACK. Sources: `portability/shim/stm32hal_on_mspm0/port/RESULTS-ROWS-2026-12-11-exti.csv` and `portability/shim/stm32hal_on_mspm0/port/EXPECTATION-gpio-exti-driver-2026-12-11.txt`. Checked 2026-12-11.

## The glass LCD

### What does TI's `lcd_write_memory` show?

Per its README, the six positions show digits 0 to 9, then letters A to Z, cycling through positions 1 to 6. Nobody looked at the glass. LCD control register 0 read `0x0000181D` and an LCD memory word changed between reads (`0x000A3A00`, then `0x000A7A00`).

### How do I take my own LCD glass's mux and frame frequency into SysConfig?

Set Mux Rate and the frequency divider; the table is in `ports/lcd-setup-mspm0l2228/README.md`. Contrast was not checked.

## Zephyr DMA

### Zephyr says "ERROR: transfer timeout (dma_callback not called)" on the LP-MSPM0L2228. What now?

Use the Zephyr tree with patches 0011 and 0012 from `portability/zephyr-drivers/patches/`. On this board the stock `chan_blen_transfer` test printed `ERROR: transfer timeout (dma_callback not called)` four times out of four, because the driver had two faults:
- Memory-to-memory ran in single-transfer mode, so one element moved per trigger and the copy never completed. Patch 0012 switches memory-to-memory to block mode.
- The destination width was shifted twice and stayed at one byte, so half-word and word copies came out wrong. Patch 0012 passes the unshifted value.

The "this platform do not support the dma channel" message and `ERROR: unfinished transfer` were seen on the G3519 only (see its FAQ); the L2228 log of the earlier run does not contain them. With both patches `dma_mspm0` passes 13 of 13 on this board and the stock `chan_blen_transfer` 4 of 4. Evidence and register readings: [the DMA experiment page](../docs/experiments/2026-11-13-zephyr-mspm0-dma-and-boards.md).

### Zephyr's DMA test passes only 6 of 13 on the LP-MSPM0L2228. What now?

Apply patch 0012. Before it, `dma_mspm0` passed 6 and failed 7 on this board. The six that passed stop at configuration or copy one byte. Every longer copy failed, and the cases after a timeout found their channel still busy because the driver had no `chan_release`. Patch 0012 adds `chan_release` (it stops the channel) and the block-mode fix, and the test then passes 13 of 13. Details: [section 5 of the DMA experiment](../docs/experiments/2026-11-13-zephyr-mspm0-dma-and-boards.md#5-why-copies-of-more-than-one-byte-failed-2026-11-13).

### `rtc_api` says "Invalid tm_year" on the LP-MSPM0L2228. What now?

Nothing fixes it yet. Zephyr's stock `rtc_api` test passes 2 of 3 on this board; `test_set_get_time` fails with `Assertion failed at WEST_TOPDIR/zephyr/tests/drivers/rtc/rtc_api/src/test_time.c:52` and then `Invalid tm_year`, so the year read back after `rtc_set_time` is outside the range the test expects. `test_time_counting` and `test_y2k` pass. The cause was not traced. Log: `portability/zephyr-drivers/logs/l2228-rtc-api.txt`; page: [the DMA experiment](../docs/experiments/2026-11-13-zephyr-mspm0-dma-and-boards.md#4-run-on-silicon-2026-11-13).

The STM32 HAL layer's low-power, RTC and LCD questions are in [FAQ-stm32-layer.md](FAQ-stm32-layer.md).

### `HAL_I2C_GetError` prints 25077 after a NACK

 The layer's header gave `HAL_I2C_ERROR_AF`, the acknowledge-failure code, a made-up number, so `HAL_I2C_GetError` returned 25077 after a NACK where ST gives 4. The header now defines it as 4 and the self-test check T8 requires it. The 25077 shows in the layer's runs on the LP-MSPM0G5187: `T8 i2c.nack_returns PASS status 1 error 25077`. If your project compares the error with `HAL_I2C_ERROR_AF`, it was right either way; if it prints or tests the raw number, rebuild on the current layer. Sources: `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/selftest-merged.log` and `portability/shim/stm32hal_on_mspm0/stm32_hal_mspm0.h`. Not saved: no run of the corrected header is logged.

## littlefs on the internal flash

### Does littlefs work on this board's flash?

Yes, with the SDK's flash controller calls and no change to littlefs. littlefs v2.11.3 needed only a new base address in the block device (`ports/littlefs-mspm0l2228/README.md`).

### The probe vanished from USB during a long reset loop

Power-cycle the probe's hub port, then run `frl restore`. It happened once, after 170 back-to-back resets with no pause between boots; fast resets are suspected, not shown. A rerun of 200 resets finished (`ports/littlefs-mspm0l2228/logs/powerloss-170.log`, `ports/littlefs-mspm0l2228/logs/powerloss.log`).

### One boot after a reset showed a counter one ahead of the last READY seen

The files were whole, so no action is needed. It showed once in 200 resets (`ports/littlefs-mspm0l2228/logs/powerloss.log`, line 14: counter 16, last READY 15, counter 210, file 210) and not in 300 more resets with a byte trace (`ports/littlefs-mspm0l2228/logs/powerloss-mixed.log`, `ports/littlefs-mspm0l2228/logs/powerloss-midwrite.log`). A reset between the counter commit and the READY line can leave a number the host never sees (11 unseen in 100 double-reset pairs, `ports/littlefs-mspm0l2228/logs/trace-mixed.txt`); that does not explain this boot.

## Mbed TLS

### Mbed TLS ECDSA or ECDH fails with `-16`

Raise the buffer-allocator heap to 6 kB or more: with 4 kB the elliptic-curve self-test, ECDSA and ECDH fail with `rc=-16`. Evidence: `ports/mbedtls-mspm0/logs/ladder-heap6144-stdout.txt`, `ports/mbedtls-mspm0/logs/ladder-heap4096-stack3584-stdout.txt`.
## Crash records

### How do I keep a record of a HardFault across the reset on the LP-MSPM0L2228?

Use `ports/crashdump-mspm0/` (README, "Add the kit to your project"). Put the kit's block in a `.noinit` section with `type = NOINIT`; a zero-init entry erases it on every boot. A software reset keeps SRAM here: 15 of 15 records survived (`ports/crashdump-mspm0/logs/final-mspm0l2228/run-summary.txt`).

### After a stack overflow the crash report shows no pc or lr. Is the record broken?

No. The stack pointer ends outside RAM (MSP 0x201fffc0) and the decoder could not read a frame there; the record has the flag `SP_OUTSIDE` and r4 to r11, and the function cannot be named. It recorded 3 of 3 (`ports/crashdump-mspm0/logs/final-mspm0l2228/decode-right-run1-fault4.txt`). The core did not lock up; why not was not checked.

## Zephyr flash driver

### The image check says REFUSE for a Zephyr image

The check's SRAM range is the SDK alias 0x20200000 and Zephyr links at 0x20000000; the four images ran. Log: `ports/zephyr-mspm0-flash-driver/logs/l2228/preflight.txt`.

## Low power

### A short pulse on a pin does not wake the chip from STOP or STANDBY. Why?

Turn on GPIO fast wake for the pin: `DL_GPIO_enableFastWakePins(GPIOA, <pin>)`. In STOP2 and STANDBY0 the pins are sampled at 32 kHz, so a pulse shorter than about 31 µs can fall between two samples, and in STANDBY1 the GPIO block has no clock at all (TI's MSPM0 reference manuals, GPIO chapter). Without fast wake, this board missed 261 of 720 falling edges on PA11 across STOP0, STOP2, STANDBY0 and STANDBY1: about two thirds of the 8.7 µs pulses in STOP2 and STANDBY0, and every pulse up to 30 ms in STANDBY1. With fast wake on, 0 of 720 were missed. One board, 2026-12-31, Rust firmware (Embassy) (`docs/research/forum-queue/evidence/2026-12-31-embassy-7513/how.md`).

### My STANDBY0 current is far above the data sheet. What is drawing it?

Compare each cause below with your program; a lit LED, a pending interrupt, a pin fighting a pull-up, a running ADC, a debugger used since the last power-on reset and a power policy never set each added more than 1 mA. Each was added alone to a program that sleeps in STANDBY0 on an LP-MSPM0L2228, and the figure is the rise over that program.

| Cause | Rise | Fix |
|---|--:|---|
| An LED left on: red LED3 (PA0 low) or the RGB red (PB10 high) | 4.4 mA or 3.9 mA | Turn it off before sleeping |
| An interrupt stays pending, so `WFI` returns at once | 1.9 mA | Clear the source; enable only interrupts you serve |
| A pin drives low against a 2.2 kΩ pull-up on the board | 1.5 mA | Drive it to the resistor's level, or leave it an input |
| ADC left repeating conversions | 1.4 mA | Stop conversions before sleeping |
| Debugger used since the last power-on reset | 1.4 mA | Unplug and replug before you measure |
| Power policy never set (the chip stays in SLEEP0) | 1.24 mA | Call `DL_SYSCTL_setPowerPolicySTANDBY0()` |
| STOP0, STOP1 or STOP2 policy | 345, 179 or 48 µA | Use STANDBY0 if your wake source allows it |
| Internal pull-up on PA18 against the board's 47 kΩ pull-down | 197 µA | Match the pull to the circuit, or turn it off |
| Waking every 100 ms and busy for 5 ms | 105 µA | Shorten the work or wake less often |
| COMP0 left enabled (high-speed mode, DAC reference) | 33 µA (146 µA in SLEEP0) | Disable it |
| ADC left powered, not converting | 33 µA | Use auto power-down, or disable it |
| VREF left enabled | 26 µA (75 µA in SLEEP0) | Disable it |
| 12 input pins enabled and left floating | 18 µA, depends on the surroundings | Leave unused pins at reset state, or give each a level |

Peripheral power switched on with nothing started added 0.9 µA and an empty timer wake every 100 ms 0.7 µA. STANDBY1 read 0.5 µA under STANDBY0.

Run 2026-12-31 on a Mac with macOS 26.5.1: TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07 (-Os, no SysConfig), DSLite from CCStudio 21.0.1, OpenOCD 0.12.0-7 for the debugger case, `tools/energytrace/etcap.py` with the board's own XDS110 (3.3 V, 2k samples a second, 18 s captures, first 6 s dropped). 3 captures of each cause, 9 of the plain STANDBY0 program (3.1 µA).

Limits: whole-board currents on the probe's 3.3 V. Three board resistors read 0.5 to 1.9 % over Ohm's law. No second meter or voltmeter, one board, room temperature; the VBAT rail on its own was not measured (`docs/research/forum-queue/evidence/2026-12-31-mspm0-standby-causes/l2228/how.md`, `rows.csv`).

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-07. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- after a flash tool was cut off mid-call, OpenOCD and DSLite both report Examination failed (-6311): the debug port answers (DPIDR 0x6ba02477) but the memory access port (AP0) is absent, while the power access port (AP4) is reachable. The flash was intact and the firmware valid; reset state was not captured, a reset line left held is the likely cause (`tools/recovery/mspm0_recover.sh`, `mspm0l2228/FAQ.md`, 2026-12-07)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| tools/recovery/mspm0_recover.sh mspm0l2228 <serial> [backup folder]: release nRST, wait-for-debug hold through the power access port (AP4), halt at the first instruction, then program the backup's main flash and read it back (AP0 came up, core halted at the reset vector; 256 kB written at 100 kHz in about 520 s, read-back equal to the backup; nothing erased beyond the programmed sectors, NONMAIN not written) | remote | proven | `tools/recovery/mspm0_recover.sh`, `mspm0l2228/FAQ.md`, 2026-12-07 |

<details>
<summary>Also tried, did not work (2)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| xds110reset -s <serial> -a toggle -d 200 (still Examination failed at 2500, 1000 and 100 kHz) | remote | failed | `tools/recovery/mspm0_recover.sh`, `mspm0l2228/FAQ.md`, 2026-12-07 |
| uhubctl power-off of only the board's hub port for 32 s (the probe came back, the memory port did not) | remote | failed | `tools/recovery/mspm0_recover.sh`, `mspm0l2228/FAQ.md`, 2026-12-07 |

</details>

Restore: frl restore <backup folder> --probe <probe serial>, or DSLite flash -c mspm0l2228/MSPM0L2228_PROBE019.ccxml -e -f -v mspm0l2228/data/shipped-main-flash.bin,0x0; read back and compare. Regions: main flash (256 kB); NONMAIN read only, never written. (`data/results/mspm0l2228.csv`)

<!-- recovery:end -->

### After `probe-rs download` on the LP-MSPM0L2228 the LED does not blink. Is `probe-rs reset` broken?

No. Run `probe-rs reset --chip MSPM0L2228 --protocol swd` after the download: the program starts at the reset, not at the end of the download. With probe-rs 0.32.0 on a Mac and TI's blink (`gpio_toggle_output`, 496 bytes), download and reset exited 0 in three rounds out of three with an ELF file and three with an Intel hex file, and the download took 1.22 to 1.31 s. The output register showed the LED pin not toggling after the download (8 of 8 reads the same) and the LED pin toggling after `probe-rs reset`, 3 of 3. Not tested: Linux, another probe, an image that sleeps in a low-power mode, `probe-rs run`. Commands and logs: [`logs/probe-rs-reset-2026-12-12`](logs/probe-rs-reset-2026-12-12/README.md).
