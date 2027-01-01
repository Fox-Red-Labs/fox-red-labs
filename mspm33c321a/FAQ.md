# What goes wrong with the TI LP-MSPM33C321A LaunchPad development kit, and how do you avoid it?

Built from the MSPM33 SDK 1.04.00.00 on an Intel Mac. Results are in `data/results/mspm33c321a.csv`. Each answer starts with the fix. Terms: [docs/vocab.md](../docs/vocab.md). 1 kB = 1,024 bytes.

**What caused it**, one tag per answer: Our mistake, Setup or handling, TI example default, Tool or docs, Chip limit, Third-party behavior, Unknown.

## Before you flash anything

### Which SDK examples can lock or rewrite the chip's boot settings, and how do you keep them off the board?

Skip the examples that put a boot configuration into NONMAIN, and check every image's map file before flashing. Two of them do not look dangerous from their names: `driverlib/aesadv_gcm_128_enc_dec` and `driverlib/aesadv_gcm_auto_128_enc_dec` add SysConfig's NONMAIN module with `cscExists = true` (their `.syscfg` files in SDK 1.04.00.00). The others are `driverlib/flashctl_nonmain_memory_write` and the `boot_manager` examples (`customer_secure_code` sets NONMAIN the same way). Every example's linker file has a `.BCRConfig` section at 0x80101800, so the check is the same for all of them: `grep -E '^ +(BCR_CONFIG|BSL_CONFIG) ' <image>.map` must show 0 bytes used. Written from the SDK files, not seen on a board.

## Measuring and wiring

### TI's `hsadc_max_freq_dma` example says it samples at 9.375 MHz. How do you measure the ADC's real rate?

Change the DMA from single-block to single-transfer mode, so each finished conversion moves one result, and time 2,000 transfers with the cycle counter. The example's DMA channel is in single-block mode, where one trigger copies the whole block, so the first ADC result is copied 2,000 times in about 50 microseconds and the array holds repeats. With one transfer per trigger the measured time was 200 ns per sample (5.0 million samples a second) whenever the trigger period was 106 ns or shorter, on 2026-10-08 with SDK 1.04.00.00. The data sheet's 9.4 million was not reached and the cause is unknown. Source: `mspm33c321a/tools/build_adc.sh`.

### An I2C scan on the Education BoosterPack finds nothing. Which pins are SCL and SDA?

Use PB13 for SCL (BoosterPack pin 9) and PB12 for SDA (pin 10). Several SDK example READMEs list those header pins as PB0 and PB1; a scan there found nothing, while the light sensor answered at address 0x44 on PB13 and PB12 (manufacturer ID 0x5449, device ID 0x3001). The pin table in CCStudio's board file for this LaunchPad matches the measured result.

### The Education BoosterPack's microphone pin ignores speech and reads noise. Is the pack seated?

Check for the pack before debugging the code: scan I2C for 0x44 and read the microphone pin (BoosterPack pin 6, PA22) over 256 conversions. On 2026-10-30 the scan found no address, the pin read mean 3,095 with a peak to peak of 3 counts at a slow rate and 60 to 85 counts when sampled every 62.5 µs, and it did not move while a Mac spoke next to the board; the joystick and accelerometer counts wandered and S2 read pressed. A seated Education BoosterPack answers at 0x44 and its joystick sits near 2,048 (`portability/boosterpacks/edumkii/examples/probe/probe.c`, build with `APP=probe` prints all of it). The stack that day was not the pack the code expected; the cause on the bench was not confirmed.

### A C++ image that allocates memory stops after its first console line. What is missing?

Give the linker a heap on its command line: `-Wl,--heap_size=32768` (and `-Wl,--stack_size=...` for a bigger stack). SysConfig rewrites `device_linker.cmd` on every build, so a `sed` on that file does nothing, and the linker warns "creating .sysmem section with default size of 0x800". An image that built `new` objects of about 12 kB printed its first line and nothing more with the 2 kB default; with 32 kB it ran. Not isolated further than that.

### A software I2C or GPIO read-back always reads low. Why?

Turn the pin's input stage on after SysConfig has set it up. A GPIO that SysConfig configures as an output has its input stage off, so reading the pin returns 0 even when the line is high. `DL_GPIO_initDigitalInputFeatures` turns it on without changing the output enable.

### CoreMark prints "ERROR! Must execute for at least 10 secs" or a garbage result at 160 MHz. What is wrong?

Pick the iteration count so the run lasts between 10 s and 26 s. CoreMark refuses a result under 10 s, and the 32-bit cycle counter wraps after 26.8 s at 160 MHz, which makes longer runs read wrong. The runs used 1.6k iterations at 32 MHz and 6k to 9k at 160 MHz.

### CoreMark per MHz is much lower at 160 MHz than at 32 MHz. Is something misconfigured?

No, this is expected and probably the flash. At 32 MHz the registers read 0 flash wait states with the code cache off and the score is 4.38 CoreMark per MHz; at 160 MHz the flash needs 2 wait states with both caches on and the score is 3.40. The registers are `FRDCNTL_M33` at 0x40029000 and `FRD_INTF_CTRL_M33` at 0x4002900C.

### After running the FreeRTOS blink example, DSLite says "Device Connection Error ... low power mode". How do you get the board back?

Pulse the board's reset line from the probe: `xds110reset -s <serial> -a toggle -d 200` (it is next to `xdsdfu` in CCStudio's `xds110` folder). TI's `rtos/kernel/blink_led` lets the chip sleep so deeply that the debug port stops answering, and DSLite cannot connect until the chip is reset. No unplugging was needed on 2026-10-08. Flash a normal image first, then continue.

### A FreeRTOS build flashes with "Verification failed: Values at address 0x00000020 do not match". What is wrong?

Change `-T./mspm33c321a.cmd` to `./mspm33c321a.cmd` in the example's makefile. TI Arm Clang 5.1.1 ignores the `-T` form (it warns `Case insensitivity of options has been deprecated; T must be written as t`), so the image links with its code at address 0x20 instead of 0x10000000 and cannot be written to flash. The failed load also leaves the flash erased, so DSLite then says `Device Connection Error`; pulse the reset line (`xds110reset -s <serial> -a toggle -d 200`) and flash a good image. Checked 2026-10-09 on SDK 1.04.00.00.

### A FreeRTOS test hangs inside an interrupt that calls `xSemaphoreGiveFromISR`. What priority does it need?

Set the interrupt's raw priority to 0x40: `NVIC_SetPriority(irq, 0x40u >> (8 - __NVIC_PRIO_BITS))`. At raw priority 0x04, which is what the config file's "maximum system-call priority 1" means with the device's 6 priority bits, the kernel's assert stops the core inside the interrupt with no fault flag set. At 0x40 the same test ran 1,000 passes clean. The prebuilt kernel library in the SDK also has no static allocation, so create tasks and queues from the heap. Checked 2026-10-09.

### A TI MSPM0 DriverLib example builds for the MSPM33 but its UART test never finishes. What is wrong?

Several MSPM0 UART examples (`uart_rw_multibyte_fifo_poll`) expect a wire from TX to RX and wait for bytes that never arrive. Add `UART1.enableInternalLoopback = true;` to the example's `.syscfg` (the app stays as TI wrote it). With it, `rxPacket` reads `MSP!` (checked over the probe 2026-10-24).

### A carried-over MSPM0 example stops at build with `DL_I2C_ClockConfig`, `ADC12_0_INST_INT_IRQN` or `DL_INTERRUPT_GROUP_1`. Can it be fixed?

Not by a rename. The MSPM33 I2C is the UNICOMM block (`DL_I2CC_` and `DL_I2CT_` names), its ADC is the HSADC block, and the interrupt-group alias is not in its DriverLib. GPIO, SysTick, timer, PWM, SPI, UART and CRC examples do move with the app untouched (`portability/everywhere/PORTING.md` section 7.1). Checked 2026-10-24.

### A DSLite `memory` read stops with "Memory map prevented reading 0x10100000". What count do you give it?

Give the count in words of the `-s` size: `-r 0x10000000,262144 -s 32` reads the 1 MB main flash. A byte count such as 1048576 with `-s 32` asks for 4 MB; DSLite writes the first 1,023.5 kB and then fails at the top of flash. Read data flash with `-r 0x80000000,8192 -s 32` (32 kB) and the boot configuration with `-r 0x80101800,512 -s 32` (2 kB). Reading each range twice gave equal files on 2026-11-08.

### The print-a-message route counted only 3 or 4 copies of my message. Did it fail?

No. TI's `uart_tx_console_multibyte_repeated_fifo_dma` prints a banner, then five numbered lines one second apart, and stops; the route starts listening after the write, so it sees 3 to 5 of them. Three runs on 2026-11-08 counted 3, 4 and 4 and each ended with an `OK:` line (`data/results/mspm33c321a.csv`, row `message_flash_repeat`). Only a run with no copy of your words fails.

### The Audio BoosterPack's tuner never finds the 440 Hz tone and the speaker is silent. What do you check?

Check the pack's seating, volume slider and the pin 8 to pin 5 wire, in that order. BoosterPack pin 5 is not routed on this LaunchPad (PA21 is the VREF- pin), so the microphone is powered from pin 8 (PB30) through one wire. On 2026-11-08 the algorithms image reported `voiced=0` in 4 of 4 runs and a Mac microphone heard nothing from the speaker at full volume (loudest sample -40.7 dB against -49.5 dB in a quiet room), so one of the three was missing. The cycle counts (`b` key) do not depend on the pack.

### The Fusion library's 6-axis result on the LP-MSPM33C321A differs from the same code on a Mac. Is the port wrong?

No. Compare within a tolerance: 572 of 1,024 updates have equal bits and the rest are at most 1.2e-7 apart. The C library's `atan2f`, `sinf` and `cosf` during start-up cause it; with the Mac's answers for those calls all 1,024 match in the emulator. The 9-axis result equals the Mac's. Logs: `ports/sensor-fusion-bench/logs/emu-mspm33c321a-Os.json`, `ports/sensor-fusion-bench/logs/emu-mspm33c321a-Os-host-trig.json`.

### Why are the Fusion library's 6-axis updates slow for the first 3 seconds?

The library's start-up phase sets the heading to zero with `atan2f`, `sinf` and `cosf` on every update. Call `FusionAhrsSkipStartup()` if the first orientation is known. Measured per update: 1.08k cycles during start-up, 343 after it. Log: `ports/sensor-fusion-bench/logs/board-mspm33c321a-summary.txt`.

### `frl flash` stops with `FRL-E033` on a large image and the LP-MSPM33C321A then stops answering. What do you do?

Write the saved main flash back with the wait-for-debug script, `mspm33c321a/tools/recover_restore.js` ("When the board stops answering", below), and write images of about 400 kB or more through CCStudio from the start: `ports/mcuboot-mspm33/host/ccs.js <ccxml> load 0x10000000 <file.bin>` wrote and read back the 417.4 kB image that had stopped OpenOCD. OpenOCD has stopped answering while writing images of 417.4, 825 and 951 kB; a 362.4 kB image went through. Log: `ports/mlperf-tiny-ti/logs/board-m33-flash-record.txt`.

### A program on the LP-MSPM33C321A stops and you do not know where. How do you find the line without a debugger?

Add the crash-dump kit, `ports/crashdump-mspm0/` (CORTEX-M33.md). It saves the fault in RAM the start-up code does not clear, resets, and prints one `CD1:` line that a script on your Mac turns into the function, the line and the reason. Here it named 36 of 36 deliberate faults of 12 kinds in 3 runs (`ports/crashdump-mspm0/logs/m33/board-mspm33c321a-O1.txt`). To have a stack overflow caught and named, set the stack limit at the start of `main`; the page has the two lines of C and the linker line.

### How do I run a test on this board without writing its flash?

Link it into RAM and load it with TI's OpenOCD: `ports/libcanard-mspm33/board/build_ram.sh` links, `ports/libcanard-mspm33/host/ram_run.py` loads and logs. Set OpenOCD's work area to 0 bytes first (`mspm33.cpu configure -work-area-size 0`): `ti_mspm33.cfg` puts it at 0x20000000, the start of the same RAM, so it can overwrite the image. Do not flash such an image with DSLite: it reports no error, and the program already in flash is what you see on the console (`regression_variant` rows `dslite-load*` and `openocd-ramload*` in `data/results/mspm33c321a.csv`, `mspm33c321a/bench/logs/regression-2026-12-23/`, 2026-12-23). Three hashes of the 1 MB flash, taken before the first RAM run, after the libcanard runs and after the isotp-c runs, were the same SHA-256 (`ports/isotp-c-mspm33/logs/flash-unchanged.txt`).

### The banner of TI's UART console example is garbled. Is the baud wrong?

No: the numbered lines after it are clean at 115200 baud. Judge the run by `> Testing...0`, `1` and `2`. Seen in `driverlib/uart_tx_console_multibyte_repeated_fifo_dma` after a DSLite flash on 2026-12-23: `==== MSPM33 Console Tes` and then unreadable bytes (`mspm33c321a/bench/logs/regression-2026-12-23/uart-console-after-dslite.txt`). The cause was not looked for.

### Why does isotp-c send extra flow-control frames when I set block size 0?

Its 8-bit frame counter starts at 0 and wraps, so one goes out after every 256 data frames. Apply `ports/isotp-c-mspm33/block-size-0.patch` (one line). Over 4,095 octets the stock library sent 3 flow-control frames and the patched one sent 1 (`ports/isotp-c-mspm33/logs/stock-run.txt`, `run1.txt`, 2026-12-19).

### Why does the chip boot twice when I pulse its reset pin through OpenOCD?

Add `poll off` after `init`. TI's `ti_mspm33.cfg` resets the chip whenever OpenOCD re-examines it, and a polling OpenOCD, suspected, re-examines it after the pulse. In the littlefs reset test 44 of 100 boots carried an extra boot with polling on and 0 of 100 with it off (`ports/littlefs-mspm33/logs/`, 2026-12-19).

### Why is the first boot in the littlefs demo log cut off?

No fix found; read the second boot. In `ports/littlefs-mspm33/logs/demo-runs.txt` the first boot's output stops partway in runs 2 and 3 (after `LS ` and after `FS block`), then a complete boot follows with its `BENCH` lines. Run 1 shows two complete boots. No log shows what cut the output.

## MicroPython on Zephyr

### MicroPython built for the lp_mspm33c321a Zephyr board prints nothing on the serial port. What is missing?

Build in a Zephyr tree that carries TI's open UART and GPIO pull requests (`ports/micropython/zephyr-mspm33c321a/zephyr-tree.sh`). Zephyr `main` of 15 October 2026 (from the [earlier experiment](../docs/experiments/2026-11-13-zephyr-m33-drivers.md); see its page) and the 4.5.0 release describe only flash and RAM for this board: no console node, no clock setup, GPIO nodes disabled. Zephyr `main` of 2026-12-07 (commit `2187a85b3e7`) has the console, GPIO, LEDs and the 160 MHz clock, so `hello_world` prints there ([experiment E30](../docs/experiments/2026-12-07-mspm33-zephyr-upstream.md)). With pull requests 116768 and 118511 merged, the banner and prompt appear on the probe's serial port at 115200 baud, and a 1 MB image with MicroPython's own settings uses 28.5 percent of flash and 32.7 percent of RAM (`ports/micropython/zephyr-mspm33c321a/README.md`).

### DSLite says "Length of block is 25172, but it should be divisible by 16" on a Zephyr image. How do you flash it?

Pad the binary with 0xFF to a multiple of 16 bytes, convert it to an Intel HEX file at 0x10000000 with `objcopy`, and flash that. DSLite writes 128-bit words, and the Zephyr hex ends in the middle of one. If DSLite was stopped partway and the next run says `Error initializing emulator (Error -261)`, `xds110reset -s <serial> -a toggle -d 200` clears it.

### In MicroPython on Zephyr, an I2C read never returns and the console goes silent. What do you do?

Reset the board and avoid reads; writes return. `readfrom` and `readfrom_mem` on the UNICOMM I2C driver from Zephyr pull request 110526 hung in three tries, while a write to an absent address returned 1 instead of an error. This may be the same cause as the missing NACK check in the entry below ([Zephyr driver page](../portability/zephyr-drivers/m33/README.md)): same driver, same symptom. It was not tested, because MicroPython was not rebuilt with the fix.

### A read from an I2C address with no device never returns on the LP-MSPM33C321A under Zephyr, and a scan shows every address answering. What is wrong?

Apply `portability/zephyr-drivers/m33/i2c-nack-timeout.diff` to `drivers/i2c/i2c_ti_unicomm.c`. The driver from Zephyr pull request 110526 never read the controller's error (NACK) flag and had no timeout, so a read of an absent device polled the empty receive FIFO forever and a zero-byte write reported success for every address. With the fix, write, read and write_read to an absent address at 0x44 return -5 at once on two boards and the console stays alive (`portability/zephyr-drivers/m33/logs/m33-i2c_probe-board1.txt`, `-PROBE013.txt`; not timed, the timeout constant is 100 ms). The hang and the all-addresses result before the fix were seen on the console but their logs were not saved. A read that returns data was not shown. The fix is not sent upstream. Recipe: [Zephyr driver page](../portability/zephyr-drivers/m33/README.md).

### Twister says every scenario is filtered with `Not supported by the toolchain: cross-compile`, or filters everything with no reason. What do you change?

Add `cross-compile` to the `toolchain:` list in the board's yaml file, and pass `--force-platform`. The board yaml files of `lp_mspm33c321a` and `lp_am13e230` list only the `zephyr` SDK variant, and the tests' `platform_allow` lists name no TI boards. `portability/zephyr-drivers/m33/zephyr-tree-m33.sh` makes the first edit with sed and `twister-m33.sh` passes the flag; scenarios written for other vendors then fail to build and can be ignored. The quoted message is from the first run and no log of it was saved.

### `gpio_basic_api` fails `gpio_port` on the LP-MSPM33C321A with `FATAL output pin not wired to input pin? (out high => in low)`. Is the GPIO driver broken?

No. Jumper two pins together and set the test's `out-gpios` and `in-gpios` to them. The overlay in this repo used one pin (PC27) for both, and the test cannot loop a pin back to itself; the driver passed the two other cases that ran, `test_gpio_config_trigger` and `test_gpio_config_twice_trigger`, and four more cases were blocked behind the failure. The same log shows `drivers.gpio.device_runtime_pm FAILED: Unknown Error`. Not looked into. Logs: `portability/zephyr-drivers/m33/logs/m33-gpio_basic_api-handler.log` and `-twister.txt`. A two-pin run with a wire was not done.

### Building the Zephyr PWM driver for the LP-MSPM33C321A stops with `fatal error: ti/driverlib/dl_timera.h: No such file or directory`. What is missing?

The MSPM33 DriverLib in the `hal_ti` module; nothing you can set in a config file fixes it. `drivers/pwm/pwm_mspm0.c` includes MSPM0 DriverLib headers, and `hal_ti` has none for the MSPM33 timers (`ports/micropython/zephyr-mspm33c321a/logs/build-pwm-attempt.txt`). The results row says the counter driver fails the same way; its log was not saved. It is not the I2C driver's problem. Details: [Zephyr driver page](../portability/zephyr-drivers/m33/README.md).

### A Zephyr 4.5.0 `hello_world` flashes on the LP-MSPM33C321A but prints nothing. Is the board dead?

No. Zephyr 4.5.0 has no console node for this board, so the app runs silently. In 3 of 3 runs the kernel tick counter (`curr_tick`) read twice with DSLite after a reset was larger the second time, which shows the kernel is running (`zephyr-upstream/logs/alive-hello-450.txt`). Build Zephyr `main` at commit `2187a85b3e7` (2026-12-07) to get a printed banner: [experiment E30](../docs/experiments/2026-12-07-mspm33-zephyr-upstream.md).

### Zephyr 4.5.0 `samples/basic/blinky` fails with `'DT_N_ALIAS_led0_P_gpios_IDX_0_VAL_pin' undeclared here`. What is wrong?

The 4.5.0 board file has no `led0` alias, so the sample cannot build. On `main` of 2026-12-07 the alias exists (red LED on PC26) and `blinky` printed `LED state: ON` and `LED state: OFF` alternately in 3 of 3 runs (`zephyr-upstream/logs/blinky-450-error.txt`, `prove-blinky-main.txt`).

### Which Zephyr samples build for `lp_mspm33c321a` today?

On `main` of 2026-12-07: `hello_world`, `blinky`, `synchronization` and `drivers/crc` build and run. `drivers/counter/alarm` fails with `#error Unable to find a counter device node in devicetree` on both 4.5.0 and `main`, and `drivers/adc/adc_dt` fails with `#error "No suitable devicetree overlay specified"` on both (`zephyr-upstream/logs/adc-450-error.txt` for 4.5.0), because the SoC file has no ADC or counter node. `basic/fade_led` compiles; the `main` board file has no `pwm` entry or alias. Sizes and logs: [experiment E30](../docs/experiments/2026-12-07-mspm33-zephyr-upstream.md).

### Where does the Zephyr console come out on a Mac, and at what baud rate?

On `main` of 2026-12-07 the console is UNICOMM12 (PA10 and PA11) at 115200 baud, on the XDS110 probe's second serial port, `/dev/cu.usbmodem<serial>1` as the check script opens it. The check script opens the port before it resets the board and holds it open (`zephyr-upstream/host/prove.py`).

## ST's HAL code on this board

The layer is `portability/shim/stm32hal_on_mspm0` (read `PERIPHERALS-mspm33c321a.md` there); every log is under `logs/mspm33c321a/`. First runs on this chip, 2026-12-08.

### ST's `SystemClock_Config` asks for 64 MHz and `HAL_Delay(100)` takes 200 ms, or a UART prints at half the baud. What is wrong?

Use the layer's clock path from 2026-12-08 or later: it feeds MCLK from the PLL's CLK0 output (CLK0 = VCO / (2 x (r + 1)), VCO 160 to 320 MHz) and sets `DL_SYSCTL_ULPCLK_DIV_1_DIV_2_DIV_2` above 32 MHz. The first version was written from the headers with the MSPM0's CLK2X form; the chip kept running at 31.9 MHz while the layer announced 64 MHz (`clock-first-run-reference-timer-dead.log` and `clock-second-run-pll-works-uart-and-tim2-wrong.log`). With the middle field of the ULPCLK divider left at 1 the UART ran at MCLK: 9600 baud measured 19,129 at 64 MHz. **Check:** the clock self-test passes 18 rows, skips 2, in 3 of 3 logs; 63.79 MHz measured for the 64 MHz request.

### A program that enables the MemManage, BusFault or UsageFault exceptions jumps to address 0 on its first fault. Why?

Copy the vector table to RAM (512-byte aligned), point `SCB->VTOR` at it and fill slots 4, 5 and 6 before setting `SCB->SHCSR`. The SDK's startup file puts 0 in the three slots; faults you do not enable escalate to HardFault, which is defined. **Check:** with that copy, a store into a read-only MPU region gave one MemManage fault with `MMFAR` equal to the address, and a fetch from an execute-never region gave IACCVIOL (`m33feat-run1.log` to `-run3.log`, line F5, F8, F9).

### ST's bit-band macros fault. What replaces them?

Plain read-modify-write or the GPIO set and clear registers. A read of 0x22000000 or 0x42000000 is a bus fault on this M33 (line F6, 3 of 3 logs); SRAM starts at 0x30000000 and flash at 0x10000000, so `SCB->VTOR = FLASH_BASE | offset` is right only with this layer's `FLASH_BASE`.

### The TRNG gives words that are the previous word shifted. How do you get independent words?

Clear the capture-ready interrupt flag, then wait for it and read; and drop the first word after start. Reading the flag and the register in a loop returned words sharing 26 of their 32 bits with the one before: 255 of 255 (`crypto-rng-overlap-before-fix.log`). The first word after the start had top byte 0xC7 in the 3 saved starts. After the fix 0 of 255 words are shifted copies and 4,106 to 4,147 of 8,192 bits are ones, 3 of 3 logs. TI's `driverlib/trng_sample` for this chip (SDK 1.04.00.00) reads without the clear, so its 50 words are shifted copies (48 of 49 neighboring pairs share 8 or more bits, 2 of 2 runs); with the one line `DL_TRNG_clearInterruptStatus(TRNG, DL_TRNG_INTERRUPT_CAPTURE_RDY_EVENT);` before `DL_TRNG_getCapture` none do, 2 of 2 runs. A counter in TI's loop saw the flag still set right after 50 of 50 reads, although the register text in SLAU962B says that reading `DATA_CAPTURE` clears it (2026-12-23, one board; `regression_variant` rows `trng-*` in `data/results/mspm33c321a.csv`). Checking that the words differ is not enough: one shifted run had 50 different words. Count the neighbor pairs where `(word >> k) == (previous & (0xFFFFFFFF >> k))` for any k from 1 to 16 instead: 28 of 49 without the clear line and 0 with it (`regression_variant` rows `trng-shift-stock` and the `regression_task` row `sdk-dl-trng-sample`; the counter itself slows the loop, so the number depends on the loop's timing).

### Which timers can run from the 32 kHz clock on this chip, and which has no prescaler?

Only TIMG4_0 and TIMG4_1 count from LFCLK; the other seven stay at 0 (`lfclk-timer-probe.log`). TIMG12_0, the 32-bit timer, ignores its prescaler field (presc 255 read 32,001,400 counts a second, the same as presc 0; `timer-clock-domains-probe.log`). The layer maps ST's TIM2 and TIM5 to TIMG12_0 and folds ST's prescaler into the 32-bit period. Above 32 MHz the seven non-advanced timers and the UART run from ULPCLK (half of MCLK), the two advanced timers from MCLK (`timer-domains-by-ulpclk-divider-probe.log`).

### TI's `aesadv_gcm` examples are the obvious AES sample. Why not start from them?

They configure NONMAIN in SysConfig and move the key through the keystore. The layer's AES code uses the key register and plain DriverLib calls and passes the specification's GCM test cases 2 and 4 in 3 of 3 logs (`CRYPTO-mspm33c321a.md`).

### After ST's `CORTEXM_ModePrivilege` example, the debugger says "Connection to MSPM33 core failed". How do you get the board back?

Connect with wait-for-debug and write a known-good image: `ccs/scripting/run.sh mspm33c321a/tools/recover_restore.js <ccxml> <saved main.bin> <readback.bin> write` (erases main flash only, 1 MB written in 28.5 s, the read-back hashed equal to the saved image). The unchanged example (STM32CubeG0, NUCLEO-G071RB) runs to its first LED write, prints one line and nothing more (`st_g0_cm_modepriv-run1.log`); every later DSLite connect fails, `xds110reset -a toggle` does not help, and CCS with `EnableWaitForDebug` connects and halts at the reset handler. It happened twice (a first build with a large `printf` trace, then a build with a hand-made trace and an 8 kB main stack), so it is not the trace or the small stack. The other three Cortex examples run (SysTick, ProcessStack, MPU) did not do it. What differs here is the example's switch of the thread to the process stack and then to unprivileged mode before an SVC. Checked from the code on 2026-12-08, cause still not found. Ruled out: a missing SVC handler (the build includes the example's own `stm32g0xx_it.c`, whose `SVC_Handler` sets CONTROL back to privileged); the layer's tick code touching privileged registers from the unprivileged thread (the disassembly of `main` between the switch and the SVC holds only `msr`, `mrs`, `isb`, one store and `svc`; `HAL_IncTick` runs inside the SysTick handler, which is privileged); a fault handler spinning with interrupts masked (ST's `HardFault_Handler` is `while (1)` with interrupts on, and a halt request cannot be masked). Left: a core reset loop (a lockup resets the chip, and a chip that reboots every few milliseconds cannot be reached, as in the half-written image row above; wait-for-debug holds the core in the reset handler and recovers it the same way). Reading DHCSR S_LOCKUP and the fault status registers right after the first boot would decide it. Do not run this example on a board you cannot reach. If it is run at all, load it only through the CCStudio wait-for-debug script so the core is held in the reset handler, with `recover_restore.js` and the saved main flash ready.

### HAL_SPI and HAL_ADC on the LP-MSPM33C321A return what?

 SPI works as a controller on UC2 (PB18 SCLK, PB17 PICO, PB19 POCI), 8-bit frames, blocking; the `_IT` and `_DMA` forms run to their end inside the call. Build with `-DFR_SPI_INTERNAL_LOOPBACK` to join the block's output to its input inside the chip and leave the pins alone: 16 bytes go out and come back equal in 3 of 3 logs (`logs/mspm33c321a/selftest-postfix-run1.log` to `-run3.log`, row T18). The ADC is the HSADC block (ST channels 0 to 3 are PA27, PA26, PA25 and PA24), 12 bits, polled, with the chip's internal 2.5 V reference; a pad pulled up reads 4095 and pulled down about 128 (self-test line T19, same logs, PA25, nothing wired). Interrupt and DMA starts, continuous mode, the temperature sensor and the analog watchdog return HAL_ERROR. I2C, flash and the watchdog still return HAL_ERROR on this chip.

### The M33 image hangs in `HAL_Delay`, or `SysTick_Handler` is the SDK's empty one. Why?

 The build script linked `o*.o`, which sorts `o10.o` (the SDK start-up file) before `o2.o`; with more than nine objects the start-up file's weak `SysTick_Handler` won over the layer's, so the tick never counted. `build_mspm33.sh` now links the objects in compile order; the map must show `SysTick_Handler` next to `HAL_IncTick`. Runs made with the old script (the first selftest runs of 2026-12-08 night, which stopped after the BOOT line) are discounted.

### An ST Nucleo example that toggles PA5 (F4 or G0 `GPIO_IOToggle`) runs but the LED never changes and the console prints nothing. Why?

 ST's Nucleo boards put the LED on PA5; on this LaunchPad PA5 is another pin. The build must carry `-DFR_ST_PINMAP -I<layer>/boards/mspm33c321a` so PA5 becomes the green LED (PC27). Without it the program runs (the tick counts) and writes the wrong pin. Built that way, the F4 example toggles every 0.103 s in 3 of 3 logs (`logs/mspm33c321a/st_f4_iotoggle-postfix-pinmap-run1.log` to `-run3.log`). The three `st_f4_iotoggle-postfix-run*.log` files without the flags are the failing case. A 1.0 s toggle seen once in a scratch run was the previous image's console bytes still in the capture.

## Lua

All of these are from the Lua 5.4.9 port in `ports/lua/` ([README](../ports/lua/README.md)).

### Does Lua run on the LP-MSPM33C321A?

Yes. Run `ports/lua/build.sh`, flash `out-lua/lua.out` with DSLite, and open the board's first serial port at 115200 baud: Lua 5.4.9, unmodified, gives a `>` prompt with line editing. The image is 146.5 kB of flash and leaves 146.4 kB of a 160 kB heap free after start; 29 of 29 prompt checks passed in each of 3 runs on 2026-11-14. The LED was set and read back through the pin, not watched. Steps and numbers: `ports/lua/README.md`.

### The Lua prompt on the LP-MSPM33C321A answers one line late: Enter does nothing until I press another key. What is wrong?

Use the port's `board/board.c`, whose `board_getc()` drains the UART FIFO itself with the UART interrupt held off. The UART receive interrupt fires only at half full (8 bytes), and the timeout interrupt, enabled in `board/lua.syscfg`, did not fire for a lone byte. Not checked: whether the timeout setting reaches the UART register, and other timeout values. The uLisp image needed the timeout interrupt for the same symptom. Source: `ports/lua/board/board.c`.

### Building Lua for the LP-MSPM33C321A stops with `error: redefinition of 'time'`. What do I change?

Remove your own `time()` definition; the build links and runs without it. TI's `time.h` already defines `time()` as an inline call, and Lua's `math.random` seeding calls it. Source: `ports/lua/README.md`; the port defines no `time()`.

### The Lua link stops with `error: cannot find file "m"`. What is missing?

Drop `-lm` from the link line. TI's C library has the math functions inside `libc.a`, so there is no separate math library. Source: `ports/lua/build.sh`.

### The Lua build says `undefined symbol NVIC_SystemReset`. How do I reset the chip?

Write the reset request yourself: `SCB->AIRCR = (0x5FAu << SCB_AIRCR_VECTKEY_Pos) | SCB_AIRCR_SYSRESETREQ_Msk;`. The SDK's core header does not declare `NVIC_SystemReset`. Source: `board_reset()` in `ports/lua/board/board.c`.

### `board.heap()` in Lua on the LP-MSPM33C321A always reports a full heap. Why?

Hold the probe pointer in a `volatile` variable, as `heap_largest_free()` in `ports/lua/board/main.c` does. The compiler removed a `malloc` and `free` pair whose block was never used, so the probe measured nothing.

### Lua on the LP-MSPM33C321A prints `not enough memory`. What now?

Use less data, or build with a bigger heap: `HEAP=<bytes> ports/lua/build.sh`. The default heap is 160 kB, and a table of 2,000 short strings needs about 94 kB. By arithmetic (256 kB RAM minus 5.9 kB static and the 16 kB stack) a heap of about 230 kB fits; a larger one was not built. After a runaway recursion the prompt keeps working but the heap stays fragmented until a reset (`board.reset()`). Source: `ports/lua/README.md`.

### How do I leave miniterm, and how do I paste a script into the Lua prompt?

Press Ctrl-] to leave miniterm (Ctrl-T opens its menu). To paste, press Ctrl-E at the Lua prompt, send the text, then press Ctrl-D: everything between runs as one chunk with no echo. `ports/lua/host/lua_host.py` sends files this way; pasting by hand in miniterm was not tried. Close miniterm before running `lua_host.py check --port /dev/cu.usbmodem<probe serial>1`, because two programs cannot hold the port.

## MCUboot

All of these are from the MCUboot port in `ports/mcuboot-mspm33/` ([README](../ports/mcuboot-mspm33/README.md)).

### ECDSA verify fails with the SDK's MCUboot and a valid signature. What is missing?

The PKA module was not initialised. Add the PKA module to the SysConfig file so `SYSCFG_DL_PKA_init` runs before `boot_go` (`ports/mcuboot-mspm33/README.md`).

### MCUboot hangs or prints nothing after `BL start`. What do you do?

Connect with wait-for-debug: `host/ccs.sh <probe serial> inspect 2` prints where the core stopped, and `host/ccs.sh <probe serial> load` writes a working image. No mass erase is needed (`ports/mcuboot-mspm33/README.md`).

### The CCStudio scripting loader answers `Module Closed`. What is wrong?

Another program is using the scripting server. `host/ccs.sh` retries 15 times, 8 s apart (`ports/mcuboot-mspm33/logs/run-sw1-first-attempt.txt`).

### A signed image runs but MCUboot says it is not valid. What do you check?

Sign with `--align 8 --header-size 0x200 --slot-size 0x20000 --pad`; the values must match `board/layout.h`. The script is `ports/mcuboot-mspm33/host/sign.sh`.

### `imgtool` stops at `import cbor` or `import click`. What do you install?

Install `click`, `cryptography`, `cbor`, `intelhex` and `pyyaml` into the Python that runs it. The port README names the five packages.

### A sector-range erase fails on every sector. Why?

DSLite's and CCStudio's range settings are offsets from the start of main flash, not addresses. `ports/mcuboot-mspm33/README.md` has the fix.

## NONMAIN write protection

All of these are from the write-protection result in `ports/nonmain-mspm33/` ([README](../ports/nonmain-mspm33/README.md)); it is a result, not a recipe.

### A DSLite program into 0x10000000 to 0x1000FFFF fails with `Memory write failed: Timed out waiting for target to halt` after a NONMAIN change. Why?

Bank 0 sectors 0 to 31 were write-protected, and the bytes stay unchanged. The text does not name protection; cause of the text not known. Writing the saved NONMAIN sector back restored it in 1 run and 3 of 3 reads matched (`ports/nonmain-mspm33/README.md`, `ports/nonmain-mspm33/logs/restore-verify.txt`); the command line of that run was not kept.

### DSLite verify prints `Values at address 0x801018E8 do not match (expected: 0x00, actual: 0xFF)`. What does it mean?

The chip holds the unprotected configuration. The log is `ports/nonmain-mspm33/logs/dslite-verify-only.txt`.

## NONMAIN checker, SHAW and PKA

### How do I see what an SDK example would write into NONMAIN, without a board?

Run SysConfig on the example's `.syscfg`, compile `boot_config.c` with `-D__MSPM33C321A__` (without that define the compile stops at `DeviceFamily_XYZ undefined`), and give the result (`host/make_samples.sh` keeps the BCR and BSL bytes as a hex file) to `nonmain_check.py`; the report lists 43 BCR fields, 15 BSL fields, both CRCs and the flags. See `ports/nonmain-check-mspm33/host/make_samples.sh`, `ports/nonmain-check-mspm33/logs/compile-without-define.txt`, `ports/nonmain-check-mspm33/logs/report-flashctl_nonmain_memory_write.txt`.

### Where does the board's NONMAIN stand?

 The board's saved NONMAIN has both CRCs matching, debug level 0, SWD, mass erase, factory reset and the BSL enabled, bank swap and secure boot off, nothing write-protected (`ports/nonmain-check-mspm33/logs/report-live-nonmain-8k.txt`, backup read 2026-12-14).

### SHAW HMAC from polled code returns wrong tags or `-3` or `-4` (timeout waiting for the input buffer). What now?

Use the call order in rule 7 of `mspm33c321a/AGENTS.md`. The orders that failed sent the length twice or sent a full 64-byte block as the last data; the working order also adds `DL_SHAW_init` before each tag, and the three were fixed together, so which one mattered is not tested (`ports/trustzone-hmac-shaw-mspm33/README.md`, "How the calls are ordered").

### `Crypto_ECDSA_P256_sign` returns 0x34 straight away. Why?

The PKA block is not powered. The run shows status 0x34 after 2.1k cycles with the PKA's power disabled before the call (`ports/pka-usage-mspm33/logs/sign-off-run1.txt`). Suspected, not run: an example whose SysConfig lacks the PKA module gives the same status.

## TF-M

All of these are from the TF-M port in `ports/tfm-mspm33/` ([README](../ports/tfm-mspm33/README.md)).

### Does the SDK's TF-M example need a NONMAIN write?

No. Its images load at 0x10000000 and 0x00080000 only, and it passed 10 of 10 PSA checks without touching boot settings. Evidence: `ports/tfm-mspm33/logs/run1.log`.

### DSLite dies with "Segmentation fault" while "Parsing ... .cache". What now?

Retry 20 to 30 seconds later. Seen several times while the Mac was under load; no crash text was kept (`ports/tfm-mspm33/README.md`, Limits; `ports/tfm-mspm33/logs/dataflash-restore-2.txt`).

### `host/run.py` says `RUN FAILED` although 10 checks passed. Why?

The old default `--expect 11` is wrong; the program prints 10 checks, so pass `--expect 10`. Evidence: `ports/tfm-mspm33/EXPECTATION.txt`.

### GCC 14 stops with `implicit declaration of function 'SystemInit'`. What now?

Pass `-Wno-error=implicit-function-declaration`; the SDK startup file lacks the declaration. Evidence: `ports/tfm-mspm33/logs/gcc-startup-warning.txt`.

### A TF-M run left data in the data flash and `flash erase_sector` says FAILWEPROT. How do I clear it?

Erase each 2 kB sector with the register sequence in `mspm33c321a/AGENTS.md`, writing CMDWEPROTA and CMDWEPROTB to 0 before every command; sectors 0 to 14 cover what TF-M wrote. Why OpenOCD's data-bank erase fails is not known. Evidence: `ports/tfm-mspm33/logs/dataflash-restore-2.txt`.

## MLPerf Tiny runner and images

### `WARNING: Failed to get name.` appears once at the start of the MLPerf Tiny runner. Is something wrong?

No. The runner reads the end of the start-up text as the first reply, retries and carries on; seen on the Mac build (`ports/mlperf-tiny-ti/logs/host-name-retry.txt`).

### The MLPerf Tiny runner prints `ERROR 2 - loop exited before 10 seconds elapsed.` or `No response to command infer`. What now?

The five windows together last under 10 s, or one lasts over 30 s; raise or lower `--infer`. Source: `third-party/mlperf-tiny/runner/`.

### The start-up text holds `e-[AllocateTensors failed, arena N]`. What now?

The arena is too small for the model on this core; pass a larger one in bytes as the last argument of `build.sh`. Source: `ports/mlperf-tiny-ti/src/th_tflm.cc`.

## Zephyr low power

### The Zephyr console stops after the first STOP or STANDBY sleep on the LP-MSPM33C321A. Is the chip still asleep?

No, the core wakes; the console UART comes back switched off, and the next `printk` never ends. `CTL0.ENABLE` of UNICOMM12 is set before STOP and clear after it (0x19, then 0x18; 3 of 3). Set `CONFIG_PM_DEVICE=y` and give `drivers/serial/uart_mspm0.c` a PM action that sets the bit again on resume. With that change `tests/subsys/pm/system_timer_lpm` from Zephyr pull request 131354 (447b0b134fa2) passes 3 of 3 in both policies; without it both hang 3 of 3. Tested 2026-12-31.

### How long does the MSPM33C321A take to wake from STOP or STANDBY on a timer?

About 22.5 us from STOP and 84 us from STANDBY0 or STANDBY1, from the LFCLK timer event to the first instruction after WFI, with interrupts masked (96 samples a state, 32 MHz, 2026-12-31). The data sheet's figure of about 27 us for STANDBY is for a wake from a pin, so allow for the longer time when a timer wakes the chip.

## Zephyr flash driver

### The driver source uses FLASHCTL_WEPROTA_SECTORS, which pull request 91500 does not define

Apply `ports/zephyr-mspm0-flash-driver/m33-rename-fix.patch`.

## probe-rs target file

### probe-rs says the chip was not found in the list of known targets

`probe-rs chip info` takes no `--chip-description-path` in 0.32.0; use `read`, `download` or `verify` with the option (`ports/probe-rs-targets-ti/logs/probe-rs-cli-syntax.txt`).

### Can probe-rs flash and run a Rust program on the LP-MSPM33C321A?

Yes, with a target file added by hand; probe-rs has no built-in MSPM33 target. Copy [`MSPM33C321A_Series.yaml`](../ports/probe-rs-targets-ti/targets/MSPM33C321A_Series.yaml), delete every `!Generic` region so only main flash and SRAM stay, and pass the copy with `--chip-description-path <your copy> --chip MSPM33C321A`. With that file probe-rs 0.32.0 and master 50e7dd0 each downloaded and verified an 8.3 kB Rust program 3 of 3 times, and `probe-rs run` printed over RTT (log output through the debug probe) 3 of 3. `download` does not start the new program: follow it with `probe-rs reset`, or use `run`. A script on 0.32.0 must read the output of `probe-rs verify`: with a wrong image it prints `Verification failed: contents do not match` and exits 0, while master exits 1. One board, macOS 26.5.1 arm64, firmware built with rustc 1.100.1, SWD, 2026-12-31. Not tried: large images, erase, data flash, NONMAIN (keep it out of the target file) (`docs/research/forum-queue/evidence/2026-12-31-probe-rs-mspm33/facts.md`).

### probe-rs downloads and verifies, then the new program does not start on the MSPM33. Why?

A program that turned the flash caches on was running, and `probe-rs reset` does not clear the cache register. Run `probe-rs write b32 0x4002900C 0x0` before `download`, with the same chip and target-file options. Starting from TI's 160 MHz image (register 0x4002900C reads 0x6), `download --verify` then `reset` started the new program 0 of 3 times on 0.32.0 and on master; with the write first it started 3 of 3 on each. The download reported success in the failing runs. The likely cause is stale cache lines; the cache contents were not read. The reset pin was not tested as a cure (`docs/research/forum-queue/evidence/2026-12-31-probe-rs-mspm33/facts.md`).

## wolfSSL

### A wolfSSL build with `ARM=1` prints `GMAC     test failed!`. What do you change?

Build without `ARM=1`. The Thumb-2 assembly image, built with `ARM=1 SP=asm` at 32 MHz, builds (439.6 kB, `ports/wolfssl-mspm33/logs/asm-32-armasm-size.txt`), but `wolfcrypt_test` stops at the GMAC test after 28 algorithms pass, in 3 of 3 runs, so the later algorithms are untested and its speeds are not validated (`ports/wolfssl-mspm33/logs/asm-32-armasm-run1.txt` to `-run3.txt`). `ARM=1` with the default `SP=c` was not tried. The cause is not isolated.

### The wolfSSL benchmark prints `InitRNG (SHA-256 init bench) failed -199`. Is the TRNG broken?

Reset the board and run again, and read the whole log: the grader printed `RUN OK` on the failing run. Seen once in 12 runs, at 160 MHz, after `FRL SEED error -1` (the seed read timed out); the other 11 runs show no seed error (`ports/wolfssl-mspm33/logs/c-160-run3.txt`, `ports/wolfssl-mspm33/logs/c-160-grade3.txt`). The cause is not known, and whether a reset always clears it was not checked.

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-23. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- rtos/kernel/blink_led sleeps so deeply that the debug port stops answering (Device Connection Error, low power mode) (`mspm33c321a/FAQ.md`, `mspm33c321a/AGENTS.md`)
- A flash write cut off half-way: the image faults at boot (CFGAP_BOOTDIAG 0x07), the core never stops for the debugger (`mspm33c321a/AGENTS.md`, 2026-10-22)
- An image that writes NONMAIN or the boot configuration at 0x80101800 (`mspm33c321a/FAQ.md`, `mspm33c321a/AGENTS.md`)
- An OpenOCD write of an 825 kB image through frl flash stopped answering mid-write (FRL-E033); afterwards OpenOCD, DSLite and xds110reset all report Device Connection Error (`mspm33c321a/AGENTS.md`, 2026-11-20)
- Third OpenOCD write of a 951 kB image through frl flash in one session stopped mid-write (FRL-E033), then FRL-E006: OpenOCD could not attach (the first two writes that session had passed) (`portability/holiday-lights/boards/mspm33c321a/README.md`, 2026-11-29)
- ST's CORTEXM_ModePrivilege example, unchanged, left the chip unreachable for DSLite twice ("Connection to MSPM33 core failed", also after xds110reset -a toggle); cause not found (`mspm33c321a/FAQ.md`, `mspm33c321a/AGENTS.md`, 2026-12-08)
- A run of TF-M (ports/tfm-mspm33) left 6.0 kB in the data flash at 0x80000000; TI's OpenOCD flash erase_sector on that bank printed FAILWEPROT on every sector, cause not known (`ports/tfm-mspm33/logs/dataflash-restore.txt`, `ports/tfm-mspm33/logs/dataflash-restore-2.txt`, `ports/tfm-mspm33/logs/dataflash-restore-2-att1-openocd.txt`, `ports/tfm-mspm33/logs/dataflash-restore-2-att2-openocd.txt`, `ports/tfm-mspm33/logs/dataflash-restore-2-att3-openocd.txt`, 2026-12-14)
- An OpenOCD write of a 417.4 kB image through frl flash stopped mid-write (FRL-E033), then FRL-E006: OpenOCD could not attach; images of 144.5, 188.1 and 362.4 kB had been written that session (`ports/mlperf-tiny-ti/logs/board-m33-flash-record.txt`, 2026-12-14)
- Regression bench, 2026-12-22: its RAM-fill image had an 88 byte load block, not a multiple of the 16 byte flash word. DSLite erased main flash and refused the block ('it should be divisible by 16'). With main flash blank every later DSLite connect reported low power mode or a connection error, the flash of the backup included. Data flash was not written. The bench now refuses such an image before any flash (`docs/research/regression-bench-2026-12-22.md`, 2026-12-22)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| xds110reset -s <serial> -a toggle -d 200, then flash a normal image (for the deep-sleep lockup) | remote | proven | `mspm33c321a/FAQ.md`, date not recorded |
| Wait-for-debug (EnableWaitForDebug before connect, or the pwrap.js register sequence), then loadBinaryProgram of the saved main flash (1 MB read-back hashed the same; no mass erase, NONMAIN untouched; also runs from the Digital Lab. Worked again on 2026-11-20 after a cut-off OpenOCD write: node-run.mjs flash with the prebuilt blink, then DSLite wrote and verified an 825 kB image. Again on 2026-11-29: mspm33c321a/tools/recover_restore.js through CCStudio's scripting/run.sh (absolute paths for the ccxml), image converted with tiarmobjcopy -O binary, written in 19 s, then frl verify-image OK; the next flash went the same way. node-run.mjs needs node-hid, not installed on the Mac that day) | remote | proven | `mspm33c321a/AGENTS.md`, 2026-11-29 |
| CCStudio scripting wait-for-debug script mspm33c321a/tools/recover_restore.js (flash write of the backup main-flash.bin, then read back) (restored after both lockups, read-back equal to the backup; DSLite itself could not connect. Again on 2026-12-15 after a 417.4 kB OpenOCD write stopped: 1 MB written and checked in 21.8 s, main flash and NONMAIN then read back equal to the backup. 'Error: Module Closed' before the connect means another debug session holds CCStudio's scripting server: run it again) | remote | proven | `mspm33c321a/tools/recover_restore.js`, `mspm33c321a/FAQ.md`, 2026-12-15 |
| Register-level sector erase of the data flash with the core halted: per sector (0x80000000 + n * 0x800, n = 0 to 14) write 0 to FLASHCTL CMDWEPROTA (0x500431D0) and CMDWEPROTB (0x500431D4), CMDTYPE (0x50043104) = 0x42, CMDADDR (0x50043120) = the sector address, CMDEXEC (0x50043100) = 1 (cleared what the TF-M run left; read back blank twice (sha256 2d864c0b789a4321, as before the run); main flash and NONMAIN unchanged) | remote | proven | `ports/tfm-mspm33/logs/dataflash-restore-2.txt`, `ports/tfm-mspm33/logs/dataflash-restore-2-readback.txt`, 2026-12-14 |
| mspm33c321a/tools/recover_restore.js with the backup main flash (wait-for-debug connect, erase MAIN only) after the RAM-fill image erasure (once. Main flash (1 MB at 0x10000000) read back equal to the backup (sha256 starts be624b9b2907); data flash (32 kB at 0x80000000) read back equal to the backup (sha256 starts 2d864c0b789a). No mass erase, NONMAIN not written. The read-back files are on the lab Mac, not in the repo) | remote | proven | `docs/research/regression-bench-2026-12-22.md`, 2026-12-22 |

<details>
<summary>Also tried, did not work (2)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| xds110reset and a USB replug (for the half-written image) | remote | failed | `mspm33c321a/AGENTS.md`, 2026-10-22 |
| OpenOCD flash erase_sector 2 0 14 on the data flash (FAILWEPROT on every sector in all 3 tries, also after reset halt; cause not known) | remote | failed | `ports/tfm-mspm33/logs/dataflash-restore.txt`, `ports/tfm-mspm33/logs/dataflash-restore-2-att1-openocd.txt`, 2026-12-14 |

</details>

Restore: CCStudio scripting loadBinaryProgram with FlashEraseSelection Erase MAIN memory only. Regions: main flash at 0x10000000 (1 MB); never NONMAIN or 0x80101800. (`mspm33c321a/AGENTS.md`)

<!-- recovery:end -->
