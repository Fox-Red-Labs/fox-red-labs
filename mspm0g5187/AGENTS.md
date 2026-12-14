# AI assistant notes for the TI LP-MSPM0G5187 LaunchPad development kit

Its neural processing unit (NPU) ran the room-occupancy model of this repo 16.7 times faster than the CPU, that TI's wake-word example does not use the board's own microphone, and that several TI examples hang or read nonsense on this board. This file is the short list, each item from runs on one board unless it says otherwise.

Terms: [docs/vocab.md](../docs/vocab.md) and the [LP-MSPM0G5187 FAQ](FAQ.md) in the Fox Red Labs repo. In short: **NPU** is the chip's neural processing unit; **NNC** is TI's neural network compiler; **SysConfig** is TI's tool that writes a chip's pin and clock setup code; **DriverLib** is TI's C library for the chip's parts; **DSLite** is the command-line flasher inside UniFlash; **backchannel UART** is the serial port that comes through the debugger's USB cable. 1 kB = 1,024 bytes. Checked 2026-10-08 to 2026-10-10 on an Intel Mac, macOS 15.7, with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.26.3, UniFlash 9.6.0 and xPack OpenOCD 0.12.0-7, on one LP-MSPM0G5187 Rev. A (probe firmware 3.0.0.38).

**How to use it.** Copy this file into the top folder of your own project as `AGENTS.md`. Most coding assistants read that name; for one that reads `CLAUDE.md`, copy it under that name or add the line `@AGENTS.md` to your `CLAUDE.md`. Paths below in backticks starting `mspm0g5187/` or `data/` are in the Fox Red Labs repo; they are not in your copy, and links in this file only work inside that repo.

## The board

| Part | Fact |
|---|---|
| Chip | MSPM0G5187: Arm Cortex-M0+ at 80 MHz, 128 kB flash, 32 kB RAM, TinyEngine NPU (`mspm0g5187/README.md`) |
| LEDs | Red, green and blue; the blink output read with the debugger is PA17 (`data/results/mspm0g5187.csv`) |
| Serial | UART0 PA10 and PA11, loop-tested at header J4 pins 34 and 33 with the J101 RXD and TXD shunts off (`data/results/mspm0g5187.csv`) |
| Audio | Onboard microphone into a PCM1809 audio ADC, then I2S on PB10, PB11 and PB12; jumper J6 powers both (`mspm0g5187/FAQ.md`) |
| Headers | Pins fitted on J1 and J3 only; J2 and J4 are bare, so BoosterPack SPI and pins above 30 are not reachable (`mspm0g5187/FAQ.md`) |
| SPI | The 2x4 header J20 by the microSD slot carries one SPI port on PB6 to PB9 (`mspm0g5187/radio/README.md`) |
| I2C | Header pins 9 (PA9, clock) and 10 (PA8, data) (`mspm0g5187/FAQ.md`) |
| Debugger | XDS110 with EnergyTrace on the board, shipped on firmware 3.0.0.38 (`mspm0g5187/FAQ.md`) |

## Start here

| Step | This board |
|---|---|
| Tools | MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.26.3, UniFlash 9.6.0, xPack OpenOCD 0.12.0-7, probe firmware 3.0.0.38 (`mspm0g5187/README.md`) |
| Probe serial | `xdsdfu -e`, from CCStudio's `ccs_base/common/uscif/xds110/` folder |
| Back up | No `backup.py` recipe. Do it before the first write: TI ships no source for the 424 B factory program, so the backup is the only copy. Plan used on this board: DSLite `memory` reads of main flash (`-r 0x0,0x8000` words, 128 kB) and data flash (0x41D00000, 8 kB), each read twice and compared; copies are in `mspm0g5187/data/` |
| Build TI's blink | `cp -R <SDK>/examples/nortos/LP_MSPM0G5187/driverlib/gpio_toggle_output .` then `../mspm0g3507/mcu-bench/sdk-common/sdkmake.sh gpio_toggle_output/ticlang` (3.2 to 5.8 s) |
| Flash | `<UniFlash>/dslite.sh --mode flash -c MSPM0G5187_<serial>.ccxml -e -f -v -u gpio_toggle_output/ticlang/gpio_toggle_output.out` (4.7 to 6.4 s; the `.ccxml` is `mspm0g5187/MSPM0G5187_<probe serial>.ccxml` with your serial) |
| Check | `python3 tools/check/blink.py --board mspm0g5187 --probe <serial>` (PASS on TI's factory image, PA24 toggled) |
| Restore | `<UniFlash>/dslite.sh --mode flash -c <ccxml> -e -f -v backup-flash.bin,0x0` or OpenOCD `program backup-flash.bin 0x0 verify`; read back and compare |

## If you see this

| What you see | Cause | Do this | Check |
|---|---|---|---|
| "OK Kilby" never lights the LED | `wakeword_detection_ai_npu` reads an analog microphone on PB22, not the onboard one | Stack a BOOSTXL-EDUMKII, or use the I2S port in `mspm0g5187/wakeword/` (its microphone run needs the radio wires off header J20) | LED lights |
| The program waits forever on `tvmgen_default_finished` | A debugger `reset halt` then `resume` during an NPU run leaves the NPU stuck (5 of 6 times) | Flash with DSLite so the image starts itself, then halt and read without a reset | All 20 vectors match |
| `adc12_monitor_supply` reads codes of 540 to 674 that drift | Channel 15 is header pin PA15 here, not the supply divider | Do not use this example to read the supply on this board; the G3507 reads a steady 1,796 to 1,797 | Code is steady |
| Debugger shows `SYSCFG_DL_SYSCTL_CLK_init` and nothing happens after a good flash | Seven SDK examples wait for a low-frequency oscillator bit (0x800 at 0x400B0204) that never sets: `sysctl_hfxt_run`, `sysctl_mclk_syspll`, `ecg_anomaly_detection_ai` and `_npu`, three `motor_bearing_fault` | Skip those examples | Others run |
| `GCONV layer NOT offloaded to TI-NPU` | That layer stays on the CPU, so the 30k model gains only 2.3 times against NNC's CPU build | Accept it | Speedup near 2.3 |
| `scan=none` from the Sensors BoosterPack | The stack is not seated | Unplug USB, press the BoosterPack straight down so its pin 1 (3V3) sits in J1 pin 1, replug | `scan=40,44` |
| `tmp117=none` with the ribbon cable in | The TMP117 sits on the break-away strip, joined only by the flat cable; cause not found | Try a second cable or another LaunchPad | `0x48` answers |
| I2C scan shows every address from 08 to 77 after plugging the flat cable | The cable is in end for end, which connects the clock line to ground | Unplug USB, turn the cable around, push both ends in and press the latches flat | Scan returns `40,44` |
| `bmi=none` while humidity and light read | Cause not found; the BMI160 should answer at 0x69 | None found | Not fixed |
| CC1407P replies are all `04 02 f0 00` | The PICO wire (PB8) sat one socket off, in radio pin 16 instead of 15 | Move the wire to radio pin 15 | Replies are valid |
| Transmit ends with status `0x8A` after a change of protocol | The radio keeps the image of its first transmit since its last reset | Close and reopen TI's host driver (pulses RESET_N, about 50 ms) between protocols | Transmit goes |
| 200-byte packets return `TRX_Host_No_Resources`, 20-byte ones go | A stored but unpersisted config keeps holding buffer space (suspected) | Persist each config right after storing it | 200-byte packets go |
| A retargeted G3519 example fails with `undeclared identifier 'UART0'` or `'SPI1'` | The example folder holds TI's generated `ti_msp_dl_config.c` and `.h` for the G3519, which the source includes before SysConfig's own | Delete both from the example folder (not `ticlang/`) and build again | 79 of 122 `driverlib` examples build |
| Retargeted DMA example waits forever, `gDstData` correct | SysConfig moved the channel to 1; the handler tests channel 0 | Keep the `DMA_CH0` assignment in the `.syscfg` | `gChannel0InterruptTaken` 1 |
| DSLite "Connection to MSPM0 core failed" after a retargeted TI Drivers example | Its linker file is the G3519 map, so the stack top is outside the RAM | Wait-for-debug hold, then program the backup | Main and data flash equal the backup |
| ST HAL ADC code reads the wrong pin, or `ADC_CHANNEL_12` returns `HAL_ERROR` | ST channel numbers are not chip channels: ST 0 to 11 are chip channels 2, 4, 5, 7, 9, 10, 11 and 14 to 18 (PA25, PB25, PB24, PA22, PB19, PB18, PB17, PA16 to PA12) | Use the map in `portability/shim/stm32hal_on_mspm0/README.md`; ST 12 and up return `HAL_ERROR` | Pull-up reads 4094 or 4095 and pull-down 0 (`portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/adc_pull_probe-run1.log`) |
| ST HAL or LL ADC program converts only once after a start | The converter's enable bit clears after every single or timer-started sequence, and the first conversion needs about 2 ms after power-up | Set the enable bit again for each software start; wait 2 ms after `DL_ADC12_enablePower`; for a timer trigger set it again from the end-of-sequence interrupt (done in `portability/shim/stm32hal_on_mspm0/stm32_hal_adc_g5187.inc`) | Self-test T30 and T31: 62 and 125 DMA callbacks in 2001 ms (`portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/selftest_adc3-run1.log`, 1 log) |
| ST analog watchdog thresholds are 0, or it fires at its limit | `__LL_ADC_DIGITAL_SCALE` was a stub returning 0; the window comparator flags only above the high and below the low threshold | `LL_ADC_RESOLUTION_*` are bit counts and the scale is `(1 << bits) - 1`; a result equal to a threshold is inside | Self-test T27 and T28 (`portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/selftest_adc3-run1.log`, 1 log) |
| ST's `ADC_AnalogWatchdog` fires with nothing wired to ST channel 4 (PB19, J2 pin 14) | The floating pin reads outside ST's 511 to 2559 window | Hold the pin with `-DFR_ADC_BENCH_PULL_UP` or `-DFR_ADC_BENCH_PULL_DOWN`, or wire a source | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/st_adc_awd_float-run1.log` (fires after each of 5 presses); `st_adc_awd_up-run1.log` (held by a pull-up, same) |
| ST sample-time names (`ADC_SAMPLINGTIME_COMMON_1`) give very slow conversions | An older layer build passed the made-up names to the converter as a count of ADC clocks | Names from 0x4000 give the 500-clock default (fixed 2026-12-08) | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/st_adc_timer_dma-run1.log`: a 160 ms buffer period |
| ST `ADC_MultiChannelSingleConversion` prints nothing | `ADC_CHANNEL_VREFINT` has no input here, so `HAL_ADC_ConfigChannel` returns `HAL_ERROR` and the example stops in `Error_Handler` before the console opens | Use the temperature channel or an external pin | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/st_adc_multichannel-run1.log` (no output); a debugger read put the program counter in `BSP_LED_On` (not saved) |
| `HAL_DAC_*` returned `HAL_ERROR` | No DAC12; the layer now drives the comparator COMP0's 8-bit DAC on PA11 (J4 pin 33), which is also the backchannel UART's receive line | Take the J101 receive shunt off before you load the pin; the DAC builds and has not run | Self-test T35 and T36 are built, not run: the pad voltage is unmeasured (`portability/shim/stm32hal_on_mspm0/stm32_hal_dac_g5187.inc`) |
| An LL ST example never sees its scripted button | LL programs do not run the HAL tick that scripts the press | Build with `-DFR_PB_SCRIPT -DFR_PB_SCRIPT_LL` (a 1 kHz TIM6 tick calls `UserButton_Callback` every 3 s) | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/ll_adc_sw-dev1.log`: 6 presses, one conversion each (1 log) |
| ST HAL example that uses the DAC prints one character a second | The DAC output on PA11 holds the UART receive line at a mid level, BUSY never clears, and the transmit waited its 1000 ms timeout per character | Wait for the end-of-transmission flag (layer fix, 2026-12-08), or take the J101 receive shunt off | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/st_adc_singleconv_it-before-uartfix-run1.log` against `st_adc_singleconv_it-run1.log` |
| ST's TriggerTimer_DMA runs at 700 Hz, ST's AnalogWatchdog floating pin fires | ST's own clock set-up is 56 MHz; a floating pin reads outside ST's 511 to 2559 window | Nothing to fix; the checker now expects 91 ms per pair and accepts a floating pin that fires | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/st_adc_timer_dma-run1.log`, `st_adc_awd_float-run1.log` |
| SPI rate is 16 Mbit/s after ST's 64 MHz set-up; the divider register reads 0 | At a CPU clock above 32 MHz the UNICOMM block's mode write inside `DL_SPI_enablePower` is lost, so the block stays a UART and its SPI registers ignore writes; then the block's clock is MCLK, not ULPCLK | Fixed 2026-12-08: the layer writes the mode again after the power-up delay (`fr_uc_mode`) and divides MCLK. In your own DriverLib code, set the mode again and read it back | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/selftest_clock-postfix-run1.log` (C10 passes) |
| A log shows two starts, or a start before the example began | The capture opens before the flash, so the first lines are the image that was on the board before; no reboot | Read the lines after the `# flash finished` line `run.sh` writes (older logs: after the flash, about 30 s in) | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/st_adc_awd_down-run3.log` (the lines at 1.1 to 3.9 s) |
| `HAL_Delay` hangs after a build with 10 or more objects; the debugger shows `Default_Handler` with VECTACTIVE 15 | The startup file's weak `SysTick_Handler` beat the layer's weak one because `o10.o` sorted before `o2.o` on the link line | `build.sh` links in build order; `HAL_Init` now returns `HAL_ERROR` when the tick vector is the startup default | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/selftest_clock-postfix-run1.log` (runs and passes) |
| `ioc2ti.py` pin map, then a hard fault in `HAL_GPIO_WritePin` | ST writes several pins in one call and the hook moved single pins only | Layer splits multi-pin masks under `-DFR_ST_PINMAP` (2026-12-08); LL GPIO calls are not mapped | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/st_cmx_oc-run1.pins` |
| DLMS meter: low authentication gets no UA, clock writes land 5 hours late | No demo keys in the normal build; TI libc `mktime` uses US Central time | Build with `-DMETER_DEMO_KEYS` for the test; define `__mktime64` as UTC (`ports/dlms-cosem-st/board/utc_mktime.c`, linked since 2026-12-08; any ported code that keeps time needs it) | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/metering/dlms-board-run1.log` (35 of 35), `metering/dlms-board-localtz-EST.log` (the 5 hour failures) |
| Class B test resets every 36 ms for ever | A watchdog (boot) reset clears SRAM and the shutdown storage, so the test's marker is lost | Marker in a flash page (now in `portability/classb-selftest/port/stl_port_mspm0.c`); recover with `mspm0_reconnect.sh` and a different image | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/metering/classb-board-noretain-run1.head`, `metering/classb-board-run1.log` |
| A UNICOMM-based ST I2C or SPI program uses the wrong pins | ST's `I2C1` to `I2C4` are UC1 (PA8 SDA, PA9 SCL; J1 pins 10 and 9) and `SPI1` to `SPI4` are UC3 (PB9, PB8, PB7; header J20); controller mode only | Use those pins | Self-test T7 and T8 (`portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/selftest_unicomm-run1.log` to `-run3.log`) |
| ST SPI example image grows by 80 bytes between two builds on one day | The scripted button's interrupt call was added to the layer (`fr_pb_script_tick` 64 bytes, `HAL_IncTick` and `BSP_PB_Init` 8 bytes each); the ADC fixes are not in it | Compare symbol sizes with `tiarmnm -S -t d` | `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/st_spi_size_explained.txt` |
| A flash write was stopped part-way and every call fails: `frl identify` says FRL-E008 (or FRL-E010 on an older frl), OpenOCD stops with `xds110 command 0x0f returned error -615`, DSLite says "Connection to MSPM0 core failed" | The stopped write left the reset handler erased, so the core faults at boot and the chip resets in a loop (reset cause 0x15). An older `frl identify` then ran its C2000 DSLite read, which leaves the debug port refusing OpenOCD. Unplugging does not help here: the hub port does not cut the board's power | Run `tools/recovery/mspm0_reconnect.sh mspm0g5187 <probe serial>`: one DSLite connect (its core error is expected), then a hold and halt with nothing written. Then write the backup's main flash (`frl restore`, or the same script with the backup folder). Never stop a script while it writes flash, and do not run `frl identify` on the looping chip | Step 5 shows DHCSR bit 17 set and `frl identify` names the G5187 (`mspm0g5187/bench/logs/recovery-2026-12-08/README.md`, logs 03 and 06) |
| MLPerf Tiny keyword-spotting model scores 3 of 20 on the board | The model takes float input (the pad comes before the scaling, so `skip_normalize` cannot drop it) and was fed int8 | Pass a float array; `output_int=true` still gives int8 logits | 18 of 20 as on the host |
| Backchannel serial shows nothing and the receive buffer holds the board's own start-up text | A loop wire joins PA10 and PA11 (J4 pins 34 and 33) | Take the wire off and fit the J101 shunts, or read results through the debugger | Host sees `m-init-done` |
| MicroPython pystone stops with `maximum recursion depth exceeded` on the minimal image | The minimal build's 1.5 kB stack minus a 512 B guard cannot hold the benchmark's calls | `make BOARD=g5187 VARIANT=min STACK_LEN=0x1000` (`mspm0g5187/bench/micropython/pystone-min-first-attempts.txt`) | Three pystone runs print |
| Arduino layer on this board has no heap and a 256 B stack | SysConfig writes `--stack_size=256` for this chip, not 512, so the build's linker-file edit missed it | `portability/arduino/build.sh` now matches any stack size (RAM of Blink 6.2 kB once the reserve is in) | `bss` near 6.3 kB in `tiarmsize` |

Traps shared with other boards: TRAPS.md. Also: PB10 and PB11 carry both the radio's reset and interrupt and the audio converter, so do not run the microphone examples while the radio is wired (`mspm0g5187/radio/README.md`); `adc12_max_freq_dma` gives 0.547 Msps against the data sheet's 1.6, cause unknown (`mspm0g5187/FAQ.md`).

## What fits and what does not

| Program | Result | Source |
|---|---|---|
| TI blink | 528 B flash, 256 B RAM, all stack | `data/results/mspm0g5187.csv` |
| Four room-occupancy models, 500 to 30k parameters | all pass 20 of 20 vectors on CPU and NPU | `data/results/mspm0g5187.csv` |
| Radio sender image (CC1407P over SPI) | 20.4 kB flash, 5.4 kB RAM | `mspm0g5187/radio/README.md` |
| OpenThread router host (CC1354P10 build) | does not fit: 456.7 kB flash and 125.9 kB RAM needed, against 128 kB and 32 kB | `data/results/mspm0g5187.csv` |
| Zephyr | no board file in 4.4.2 | `data/results/mspm0g5187.csv` |

MLPerf Tiny keyword spotting (DS-CNN) runs on the NPU in 18.70 ms at 91.0 percent on the 4,890-clip test split (`mspm0g5187/mlperf-tiny/`); its CPU build and ResNet-8 do not fit the RAM. TI's quantization-aware training (two runs, 3 epochs each) did not beat its post-training quantization on this model: 88.9 against 89.7 percent on the first 1,000 clips on the board, so use `ptq` first (`docs/experiments/2026-11-03-mspm0g5187-mlperf-tiny-kws.md`).

NPU against CPU at 80 MHz: 2.12 ms against 35.27 ms on the 8k model (16.7 times), 3.0 times on the 500-parameter model, 1.9 times on the 30k model (`docs/experiments/2026-10-09-mspm0g5187-npu-vs-cpu.md`).

## What ran here

- One-command blink: `FRL_SYSCONFIG=<SysConfig 1.28.0 folder> python3 tools/frl/frl.py run --board mspm0g5187 --probe <serial> --pattern 150,150,150,900` builds, flashes and checks PA17 in 9.4 to 10.5 s warm (536 B image); `FRL-E021` means frl refuses a SysConfig newer than 1.26.3, and naming the folder with `FRL_SYSCONFIG` runs it unvalidated (`data/results/mspm0g5187.csv`, `time_to_blink` cli).
- Not run on this board: uLisp `analogread` and `save-image` (the port stubs the ADC and has no flash storage code; `data/results/mspm0g5187.csv`).
- Changed blink, proved by pin reads: half-period 272 ms at DELAY 8,000,000 and 135 ms at 4,000,000 (`data/results/mspm0g5187.csv`).
- CoreMark 182.79 per second at -O3 and 80 MHz (2.285 per MHz) (`mspm0g5187/README.md`).
- Interrupt latency 36 to 40 cycles, 7 more than the G3507's best (`data/results/mspm0g5187.csv`).
- Hardware AES-128 45.5 times and CRC-32 8.1 times faster than software on 1 kB (`mspm0g5187/RESULTS-mspm0g5187.md`).
- MicroPython 1.29.0 minimal image (72.9 kB flash) boots with `ports/micropython` `BOARD=g5187`; 680 to 794 pystones per second at 80 MHz (`data/results/mspm0g5187.csv`, `micropython_pystone`). Arduino layer: Blink and `boardcheck` run through `portability/arduino` `BOARD=mspm0g5187`, PA17 half periods 1,000 and 500 ms (`led_toggle_blink_check`).
- Example sweep: 174 of 203 build; 120 ran, 109 clean (`mspm0g5187/RESULTS-mspm0g5187.md`).
- CC1407P radio: 21,658 of 21,658 packets received over about 6 h 15 min (`mspm0g5187/radio/README.md`).
- Not run: power baseline and a spoken wake word heard through the onboard microphone (`data/results/mspm0g5187.csv`).

## Check a blink without looking

After a flash, prove the LED pin is toggling through the debugger: `python3 tools/check/blink.py --board mspm0g5187 --probe <your probe serial>` from the repository root (xPack OpenOCD; it reads the GPIO registers for 3 s and never writes). PASS means an LED pin enabled as an output changed state; it passed on this board on 2026-10-13 against TI's factory image. This is the check to paste into a report.

<!-- ports:start (tools/render_ports.py) -->
## Ports that ran here

Code written for other chips and tools, brought to this board. The files to copy, the command and what you see for each are in `docs/ports.md`; the method and a prompt to port your own are there too. Works ran and did what it should; Could work ran in part.

| Port | Status | Result | Evidence |
|---|---|---|---|
| A DLMS meter and a Class B style self-test on ST HAL calls, on the LP-MSPM0G5187 | Works | A DLMS/COSEM meter server on ST HAL calls passed 35 checks against a Gurux client in 3 runs, and a Class B style self-test passed 10 of 10 rows in 3 logs, on the LP-MSPM0G5187. | `portability/shim/stm32hal_on_mspm0/METERING.md` |
| Arduino display libraries on the LP-MSPM0G3507, and the core layer on the LP-MSPM0G5187 | Works | Arduino_GFX's graphics test draws on an ST7796S screen on the LP-MSPM0G3507, through a 649-line Arduino API layer under the unmodified libraries. | `portability/arduino/README.md` |
| Fixed-weight DSP (FIR, filter bank, DFT) on the LP-MSPM0G5187 | Works | A 64-tap FIR filter runs on the LP-MSPM0G5187's NPU (its neural-network accelerator), compiled with NNC, TI's neural-network compiler, 29.7 times faster than the same graph on the CPU, with byte-for-byte equal output. | `mspm0g5187/npu-dsp/README.md` |
| MicroPython 1.29.0 on the LP-MSPM0G3519, LP-MSPM0G3507 and LP-MSPM0G5187 | Works | A new MicroPython port boots on the LP-MSPM0G3519 with the MicroPython banner and drives a 3.5 inch touch screen from Python. | `ports/micropython/README.md` |
| Peanut-GB Game Boy emulator on MSPM0 and MSPM33 | Works | Peanut-GB plays Tobu Tobu Girl on the LP-MSPM33C321A with the Educational BoosterPack screen at the console's own speed. | `ports/peanut-gb/README.md` |
| Post-quantum key exchange and signatures on seven boards: LP-CC1354P10-1, LP-EM-CC2340R5, LP-AM243, LP-MSPM0G3519, LP-MSPM33C321A, LP-EM-CC2755P10 and LP-MSPM0G5187 | Works | ML-KEM-768 key exchange passes NIST's known-answer vectors on seven boards and ML-DSA-44 signatures on six, from a 36 kB Cortex-M0+ to an 800 MHz Cortex-R5F; the LP-CC1354P10-1 also agrees a key with a Mac. | `cc1354p10/pqc-join/README.md` |
| ST's STM32 HAL on TI boards through one porting layer: MSPM0, MSPM33 and the layer's other targets | Works | ST's HAL and LL calls run on six more TI boards through one layer: ST's own example programs ran with no source line changed on the LP-MSPM0G3519, G5187, L2228, L1306, C1104 and LP-MSPM33C321A, each board's self-test passes in 3 logs and again on the merged layer (23, 36, 23, 15, 14 and 15 checks). | `portability/shim/stm32hal_on_mspm0/README.md` |
| STM32 UART DMA receive with idle-line interrupt (MaJerle stm32-usart-uart-dma-rx-tx) on TI boards | Works | MaJerle's STM32 UART DMA example answers every test packet at 115200 baud on the LP-MSPM0G3519, G5187, L1306, C1104 and MSPM33C321A. | `docs/experiments/2026-10-19-stm32-usart-dma-port-matrix.md` |
| Sub-1 GHz CC1407P radio on an LP-MSPM0G5187, heard by an LP-CC1354P10-1 | Works | TI's CC1407P sub-1 GHz radio driver runs unchanged on the LP-MSPM0G5187, and an LP-CC1354P10-1 receives its packets: 21,658 of 21,658. | `mspm0g5187/radio/README.md` |
| uLisp Lisp interpreter on the LP-MSPM0G5187, LP-MSPM0G3507, LP-MSPM0G3519, LP-EM-CC2340R5, LP-EM-CC2755P10, LP-EM-CC35X1, LP-MSPM33C321A, LP-AM243 and LAUNCHXL-F2800137 | Works | uLisp, an Arduino sketch, gives a Lisp prompt on the serial port of the LP-MSPM0G5187, LP-EM-CC2340R5 and LP-EM-CC2755P10: 19 of 19 REPL (type-and-run loop) checks pass on each. | `ports/ulisp/README.md` |
| BoosterPack drivers (Educational MKII, Sharp128, Audio, Sensors MKII, NPU DSP) on LaunchPad kits of other families | Could work | Portable C cores for BoosterPacks ran: the Educational pack on the LP-MSPM0L1306 and LP-MSPM33C321A, the Sharp128 panel on the LP-MSPM0C1104, the Audio pack on the LP-AM13E230 and the Sensors pack on the LP-MSPM0G5187. The Educational, Sharp128 and Audio builds also build for the LP-MSPM0G3519, and the Educational and Sharp128 builds for the LP-MSPM0G3507. | `portability/boosterpacks/edumkii/RUN-LOG.md` |
<!-- ports:end -->

## Where the evidence lives

Start at `mspm0g5187/README.md`, then `mspm0g5187/FAQ.md` for each problem, `mspm0g5187/RESULTS-mspm0g5187.md` for numbers, and `data/results/mspm0g5187.csv` for every row. If this file gets something wrong on your board, correct the FAQ first.

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-08. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- A retargeted example whose linker file is the G3519 map puts the stack top outside RAM; the chip faults in a reset loop (DSLite: Connection to MSPM0 core failed) (`mspm0g5187/FAQ.md`, 2026-10-24)
- A flash write stopped mid-way (run script stopped while frl flash wrote ll_adc_sw, 2026-12-08 about 14:30): main flash held the new image to 0x3BCF, 0x3BD0 to 0x47FF erased (the reset handler at 0x435A and fault handlers at 0x4368 and 0x4374), the old image's tail at 0x4800 to 0x9FFF. The core locks up at boot and the chip resets in a loop (RSTCAUSE 0x15 CPULOCK, BOOTDIAG 0x07, DPREC0 alternating 0x00600003 and 0x00620003). NONMAIN untouched. frl identify then reported FRL-E010 'no answer on SWD or JTAG', and its C2000 DSLite fallback left the debug port refusing OpenOCD's xds110 connect (command 0x0f error -615) until a TI DSLite or CCStudio connect ran; identify now stops after SWD answers and reports FRL-E008. Never stop a script while it writes flash (`mspm0g5187/bench/logs/recovery-2026-12-08/README.md`, 2026-12-08)
- A Class B self-test image put the chip in a 36 ms watchdog reset loop: a watchdog reset clears SRAM, so the image restarted itself forever; recovered without an erase (`mspm0g5187/FAQ.md`, `mspm0g5187/AGENTS.md`, 2026-12-08)

Try in this order. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| sweep/results-g3519-port/tools/recover.sh with recover_halt_g5187.tcl (wait-for-debug hold), then program the backup (twice; main and data flash read back equal to the backup) | remote | proven | `mspm0g5187/sweep/results-g3519-port/tools/recover.sh`, `mspm0g5187/FAQ.md`, 2026-10-24 |
| uhubctl power-off of the probe's hub port (1-1.4 port 3), 10 s (the probe left USB within 1 s and was back 0.5 s after on, but an SRAM marker at 0x20201000 survived and the halted core stayed halted: the board keeps power) | remote | failed | `mspm0g5187/bench/logs/recovery-2026-12-08/README.md`, 2026-12-08 |
| xds110reset -s <serial> -a assert, about 2 s, then -a deassert (POR-class nRST hold), with an OpenOCD connect while held and right after (OpenOCD still got -615 while held and 0.3 s after release; DSLite reached the debug port 30 s later, so the hold may have helped, not shown) | remote | failed | `mspm0g5187/bench/logs/recovery-2026-12-08/README.md`, 2026-12-08 |
| One TI DSLite connect to wake the debug port (its core connect fails, which is expected), then the non-erasing ladder with no backup folder (wait-for-debug hold, halt at the reset vector, nothing written): tools/recovery/mspm0_reconnect.sh mspm0g5187 <serial> (OpenOCD went from -615 to DPIDR 0x6BA02477 after the DSLite connect on 3 of 3 tries; the core halted at PC 0x435A (DHCSR 0x03030003, DFSR 0x8) and frl identify then passed 3 of 3. The chip stays halted, not repaired: write the backup's main flash next (mspm0_recover.sh with the backup folder, or frl restore). frl identify now stops after SWD answers (FRL-E008), because its old fallback chain (a C2000 DSLite read) put the debug port back to -615) | remote | proven | `mspm0g5187/bench/logs/recovery-2026-12-08/README.md`, `tools/recovery/mspm0_reconnect.sh`, `tools/recovery/mspm0_recover.sh`, 2026-12-08 |
| CCStudio scripting (ccs/scripting/run.sh) with settings.set('EnableWaitForDebug', true) on CORTEX_M0P before target.connect(), then halt and read (2 of 2: core halted at its reset vector, main flash and NONMAIN read back with memory.saveData; reports Error -1266 'held in reset' once and then connects. Disconnect lets the core run back into the loop) | remote | proven | `mspm0g5187/bench/logs/recovery-2026-12-08/README.md`, `mspm0g5187/bench/logs/recovery-2026-12-08/wfd_probe_g5187.js`, `mspm33c321a/tools/recover_probe.js`, 2026-12-08 |
| tools/recovery/mspm0_reconnect.sh (non-erasing wait-for-debug ladder), then write the saved image (no erase of the chip was needed) | remote | proven | `tools/recovery/mspm0_reconnect.sh`, `mspm0g5187/FAQ.md`, 2026-12-08 |

USB hub ports recorded for this board:

- The probe's hub port does not cut power, 2026-12-08. SRAM marker test 2026-12-08: a word written at 0x20201000 through the debug port survived a 10 s `uhubctl -l 1-1.4 -p 3 -a off` (USB3 twin 1-2.4 port 3 off with it, empty), and the halted core stayed halted; the probe left USB within 1 s and was back 0.5 s after on.

Restore: OpenOCD prog.sh: program backup-flash.bin 0x0 verify. Regions: main and data flash. (`mspm0g5187/FAQ.md`)

<!-- recovery:end -->
