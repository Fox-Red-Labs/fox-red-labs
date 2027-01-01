# TI LP-MSPM0G5187 LaunchPad on a Mac: errors and fixes

Checked on the bench board 2026-10-08 and 2026-10-09 (MSPM0 SDK 2.11.00.07, UniFlash 9.6.0, probe firmware 3.0.0.38). Terms: [docs/vocab.md](../docs/vocab.md). 1 kB = 1,024 bytes.

## TI examples and tools

### TI's wake-word example never lights the LED when you say "OK Kilby". Is the onboard microphone broken?

Probably not: the example does not listen to the onboard microphone. `wakeword_detection_ai_npu` samples an analog microphone on pin PB22 (ADC channel 24) with the chip's ADC; its README says "Analog microphone connected to PB22 (AIN24)" and its code mentions a "BOOSTXL audio microphone". PB22 is BoosterPack header pin 6, where the BOOSTXL-EDUMKII BoosterPack puts its microphone. The board's own microphone feeds the PCM1809 audio ADC, which reaches the chip over I2S on PB10, PB11 and PB12, and only `device_uac_microphone_i2s` reads it. Stack a BOOSTXL-EDUMKII, or use this repo's port to the I2S microphone, [`mspm0g5187/wakeword`](wakeword/README.md): with the Mac's synthetic "OK Kilby" sent in over the serial port it detects 120 of 120, and its live microphone run waits for the CC1407P's two wires to come off J20 (PB10 and PB11 are the microphone's clock lines). Jumper J6 powers the onboard microphone and audio ADC; on the Rev. A board it ships with its shunt in place, although the user guide's jumper table lists it as unpopulated.

### DSLite prints "A firmware update is required for the XDS110 probe" on every command. Is the update required?

Not on this board. The full text is `Warning: A firmware update is required for the XDS110 probe. The current firmware is version 3.0.0.38. The probe must be upgraded to firmware version 3.0.0.43 to be compatible with this software. Click the "Update" button to update the firmware.` The board ships with probe firmware 3.0.0.38, and with that firmware DSLite still identified the chip, read and wrote flash and verified it. There is no Update button on the command line. If a command fails instead of only warning (other LaunchPad development kits on 3.0.0.31 do), update the probe: in `/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/` run `./xdsdfu -I <serial> -m`, wait 3 seconds, then `./xdsdfu -I 00000000 -f firmware_3.0.0.43.bin -s <serial> -r`, wait 5 seconds, and check with `./xdsdfu -e`. The update writes the probe, not the chip.

### TI's `adc12_monitor_supply` example reads values that drift and are nowhere near the supply voltage. Is the board faulty?

No. On the LP-MSPM0G5187 the example's ADC channel 15 is the header pin PA15 (J3 pin 27, also an I2S pin), not the internal supply divider the code comments describe: its README table lists "ADC0 | ADC12 Channel 15 Pin | PA15", while the same example for the LP-MSPM0G3507 lists no pin. Raw codes read 540 to 674 and moved while watched, where the G3507 reads a steady 1,796 to 1,797. The channel that carries the supply on this chip is not found. Until it is, treat the example's voltage as a reading of the PA15 pin.

### TI's `adc12_max_freq_dma` example captures 1k samples in 1.87 ms, which is 0.547 Msps. The data sheet says 1.6 Msps

The example as shipped is not a speed test of the chip. With TI's own settings (ADC clock SYSOSC 32 MHz setting, 62.5 ns sample time, 12-bit, DMA) 60k CPU cycles were counted at 32 MHz from start of conversion to the DMA-done interrupt, three runs the same. The G3507 with the same settings took 8.3k cycles for 1k samples. The reason the G5187 is slower with identical settings is unknown; other ADC clock and sample-time settings were not run.

### A TI example flashes and verifies on the LP-MSPM0G5187, then nothing happens. The LEDs do not move and the debugger shows the chip stuck in `SYSCFG_DL_SYSCTL_CLK_init`. What is wrong?

The example's generated start-up code waits forever for a clock-ready bit that this board never sets. Seven SDK examples do it (`sysctl_hfxt_run`, `sysctl_mclk_syspll`, `ecg_anomaly_detection_ai` and its `_npu` twin, and the three `motor_bearing_fault` examples). Reading the clock status register (0x400B0204) showed the PLL and the high-speed clock good and the low-frequency oscillator bit (0x800) clear. If you see this, open the generated `ti_msp_dl_config.c`, find the `while` loop in `SYSCFG_DL_SYSCTL_CLK_init` and take `DL_SYSCTL_CLK_STATUS_LFOSC_GOOD` out of its mask, or pick a different example. Why the bit stays clear is not confirmed.

### How long does a blink take from the terminal?

`python3 tools/frl/frl.py run --board mspm0g5187 --probe <serial> --pattern 150,150,150,900` builds TI's blink with your pattern, flashes it and times PA17 against the pattern: 9.4, 10.1 and 10.5 s on three warm runs, image 536 bytes (`data/results/mspm0g5187.csv`). The route is validated with SysConfig 1.28.0 (three runs, pin-read check, 2026-11-08), so that version needs no override. Back up first with `python3 tools/benchmark/backup.py save mspm0g5187 --probe <serial>` or leave the flag `--no-backup` off.

### What does FRL-E021 mean when `frl run` stops on the MSPM0G5187?

`FRL-E021` means only an unvalidated version of a tool is installed (`docs/frl-errors.md`), and nothing was written to the board. Here it means the installed SysConfig is not the version this route was checked on (1.28.0): set `FRL_SYSCONFIG` to its folder and run again, and the run is recorded as unvalidated.

### Does MicroPython or the Arduino layer run on the LP-MSPM0G5187, and why does the pystone benchmark stop with a recursion error?

Both run. Build MicroPython with `make BOARD=g5187 VARIANT=min` in `ports/micropython` (72.9 kB; the full image is 47 kB too big for the 128 kB flash) and the Arduino layer with `BOARD=mspm0g5187 ./build.sh` in `portability/arduino`. Flash either with DSLite: MicroPython as a raw binary padded to 16 bytes at 0x0, Arduino as the `.out`. The pystone benchmark needs a stack larger than the minimal image's 1.5 kB: `maximum recursion depth exceeded` means rebuild with `STACK_LEN=0x1000`, and use `tests/pystone_lowmem_min.py`, because the minimal level has no `x[:]` slices. Three runs gave 680, 791 and 794 pystones per second at 80 MHz. The UART block is called UC0 on this chip, so code that names `UART0` or `UART0_IRQHandler` builds and stays silent. Checked 2026-11-09, board Rev. A. The numbers are rows in `data/results/mspm0g5187.csv`.

## Ported STM32 projects (`frl.py port`)

Facts as on Bring your STM32 project, 2026-12-09.

### What is a stand-in in the port report?

A call that compiles and does nothing or returns an error. It is a gap in the layer, not in your code. The report lists each one as "stand-in" with the first line that uses it; the small application had 6 of 36. If your program depends on one, treat that feature as not ported.

### The port report says "missing" for a call, or the build says a function is undeclared. What now?

The layer has no function with that name. It is a gap in the layer, not in your code. The topic page "Pick the chip" says whether the TI part has the block at all.

### Can I port a compiled `.hex` or `.bin` from the STM32?

No. The image is fixed to ST's addresses and memory map, so the port starts from source.

### The ported application prints `ERROR,SENSOR_INIT` on the console. Is the port broken?

No log shows the port causing it. The small application (a BME280 temperature logger) prints `ERROR,SENSOR_INIT` when no BME280 is wired, because its sensor setup fails; the 2026-12-09 run printed 1 line in each of 3 runs. With a sensor wired, check the I2C pins in the report's pin table.

### The build warns `call to undeclared function 'timegm'` on the LP-MSPM0G5187. Does the program still link?

Yes, with the layer from 2026-12-09 or later. TI Arm Clang 5.1.1.LTS has no `timegm`, so the layer's `stm32_hal_compat.c` carries a weak one, and a `timegm` your project defines wins. On the LP-MSPM0G5187 its three checks (C7 to C9 in `test/spi_cr1_check.c`) passed in each of 3 runs (`logs/mspm0g5187/spi_cr1_check-run1.log` to `run3.log`). The compiler and linker text was not saved in a log. The tracker that calls `timegm` is a FreeRTOS project and ran on the LP-MSPM0G3519 only.

### ST's USB libraries are not built in the port. Why?

ST's license allows use only with ST parts. The port does not build them. Your `USBD_*` CDC calls still have bodies: on the LP-MSPM0G5187 the layer maps them onto TinyUSB, and a test of those calls echoed 256 kB with the same SHA-256 in 3 of 3 runs. That test was not a ported ST project.

### A FreeRTOS STM32 project does not build for the G5187. Why?

`frl.py port` builds a FreeRTOS project for `mspm0g3507` and `mspm0g3519` only. The layer's FreeRTOS build script (`build_rtos.sh`) has startup and port settings for the G3507 and G3519 and none for the G5187. The large application ran on the G3519. CubeMX writes the CMSIS-RTOS wrapper into the project and the build uses it; the layer adds none.

### Why did the clock drop from 84 MHz to 80 MHz in the port report?

The report shows the clock the project asked for and the clock the chip gives. The LP-MSPM0G5187 runs 80 MHz at most, so an 84 MHz project runs 1.05 times slower in code that counts CPU cycles and a 168 MHz project 2.1 times slower. The small application asked for 84 MHz and got 80 MHz.

### The build stops at a direct register write such as `no member named 'CR1' in 'SPI_Regs'`. What now?

 An MSPM0 block has no member with ST's register name. Only the SPI speed change through `CR1` is carried; every other register write stops at the compiler. If you see this, rewrite the line with a TI driver call. `REGISTERS.md` in the layer folder lists each register; only the SPI speed change through `CR1` has run on a board (3 of 3 runs on three boards), and the rest build only.

### What does "carried" mean in the port report?

The layer has code that does the job on the TI chip. "Carried" does not say the call behaved on your hardware, so run the checks on the board.

## NPU and the occupancy model

### An NPU program hangs after the first test vector and never reaches the end. What is wrong?

A debugger reset while an earlier NPU run was in progress leaves the NPU stuck. The symptom: the program waits forever on `tvmgen_default_finished`, the first test vector passes, and the NVIC shows the NPU interrupt (IRQ 12) pending but never taken. Reading the chip after `reset halt` followed by `resume` caused it five times out of six. Fix: start the image by flashing with DSLite, which runs it when the flash finishes, wait, then halt and read the results without a reset. With that sequence every NPU image ran and matched all 20 vectors.

### The occupancy model scores 90.9 percent on its test set but much less on a new day. Why?

Because the published test set shares days with the training data. The 1,001 test windows were cut in 48-minute blocks from the same room and days the model trained on, so neighbouring conditions sit on both sides; with whole days held out a fresh 8k model scores 87.7 percent overall but 40.2 percent balanced, calling 159 of 170 three-person windows empty (2026-10-09). It is the same model recipe; what changed is the question asked of it. Retrain on your own room's recordings with the day-held-out protocol (`tools/dataset/eval_occupancy.py`) before trusting a figure.

### What does the LP-MSPM0G5187's NPU not accelerate, and why is the 30k model only 2.3 times faster?

Layers outside the NPU's rules stay on the CPU. TI's NPU guide lists the limits (channel counts in multiples of 4, pooling kernels up to 4, fully connected inputs of 16 or more), and NNC's compile log for the 30k model says `GCONV layer NOT offloaded to TI-NPU`, so that convolution runs in software and the gain drops from 21.6 times on the 8k model to 2.3 times. The log gives a reason: its warning says the weights and bias in that layer could overflow the NPU's 18-bit accumulator. Whether fewer bias bits would let it offload was not tried. Source: `docs/experiments/2026-10-09-mspm0g5187-npu-vs-cpu.md`.

### The smallest occupancy network spends about 30 percent of its plain-C time converting the input. Why?

The conversion from floats to 8-bit integers takes 96,039 of the 313.4k cycles of the whole call on the LP-MSPM0G5187 (fewest over the 20 windows). The Cortex-M0+ core has no floating-point unit, so the float work runs in software; the same step takes 5.4k cycles on the LP-EM-CC2755P10 and 6,263 on the LP-AM243. The software float was not isolated as the cause. The NNC rows time the network call only, so compare them with 2.842 ms (the plain-C network without the input step), not with 3.918 ms. Detail: `portability/ai-inference/README.md`.

### `run_occ.py` prints no `R,occ` line. What now?

 The program most likely did not finish inside the wait; this has not been seen on a board, because the script has not been run on one. The wait must cover 20 windows times 16 calls: the default of 60 seconds is too short for the largest network on a 32 MHz board (94 seconds on the LP-MSPM0L2228). Run again with a longer wait, the fifth argument in seconds, and give the runs count (the fourth) before it: `... out/run/g3519-occ 3 120`.

### `run_occ.py` exits at once and starts no tool. Why?

`FRL_PROBE` is not set. The script takes the probe serial only from `FRL_PROBE` and stops before it starts any tool if it is missing. Set it to the serial `python3 tools/frl/frl.py detect` prints.

### The occupancy demo on the NPU prints `people=1` in a lit room with nobody in it. Is the model wrong?

Probably not, but it is untested. The model wants four inputs: light, sound, CO2 and motion. The Sensors BoosterPack supplies only the light, so the demo holds the other three at empty-room values. In the model's 20 test windows every lit window (115 to 157 lux) had people in it, and the bench light gave 317 lux, twice that, so the model may be reading the light as people; the other candidate is the three channels the demo holds fixed, and neither is tested. The count flickers until about sample 18 (18 seconds here) and the logits settle at sample 32: with the bench lit (317 lux) it printed 0 for 15 samples, 1 at 16, 0 at 17, then 1. Covering the sensor should bring it back to 0, which has not been tried. The run and the numbers: `docs/experiments/2026-10-10-mspm0g5187-npu-live-light.md`.

### Can the board run the MLPerf Tiny keyword-spotting model, and why did my first run score 3 of 20?

Yes: 18.70 ms on the NPU, 91.0 percent on the full test split (`docs/experiments/2026-11-03-mspm0g5187-mlperf-tiny-kws.md`). Three traps, each from that run. (1) NNC's `skip_normalize=true` only drops the input scaling when it is the model's first operation; this model pads first, so the model still takes float input and an int8 buffer is read as floats (3 of 20 right; feeding floats gave 18 of 20). (2) NNC's CPU build of the same model needs 43.7 kB of RAM and does not link into 32 kB, and ResNet-8 needs 86.5 kB even on the NPU. (3) A board that reads its own start-up text back (`m-inad` in the receive buffer) has a loop wire between PA10 and PA11; take it off and fit the J101 shunts before using the backchannel serial port, or drive the image through the debugger as `mspm0g5187/mlperf-tiny/host/swd_run.py` does.

### Does quantization-aware training get the MSPM0G5187 keyword model over the 90 percent bar?

No. TI's quantization-aware training (`TINPUTinyMLQATFxModule`, two 3-epoch attempts) scored below the post-training model: on the board, attempt 1 got 88.9 percent of the first 1,000 clips (889) against 89.7 for post-training quantization, and 90.63 percent of all 4,890 against 91.00. The fake-quantized model scored 89.9 to 90.5 on the 1,000 during training, so the exported int8 file loses 0.6 to 0.7 points in TI's convert-and-fold step; the training itself gained nothing, possibly because the stored features have no augmentation. The first 1,000 clips are harder than the full split for every model tried. Rows: `kws_accuracy` in `data/results/mspm0g5187.csv`; files in `mspm0g5187/mlperf-tiny/results/`.

### Why has the MLPerf Tiny UART runner not been run on the MSPM0G5187?

The UART image is built but the backchannel pins carry a loop wire on this bench: the board read back its own start-up text (`m-inad`). Take the wire off J4 pins 33 and 34 (PA10 and PA11) and fit the J101 shunts, then run the benchmark's unmodified host runner against `firmware/build.sh`'s UART image. Until then the numbers come from the debugger-driven image (`host/swd_run.py`), which uses the same model, clips and timing loop.

### Why does the CPU build of the MLPerf Tiny keyword model not link on the MSPM0G5187?

The NNC CPU build (`type=soft`) of the same DS-CNN needs 43.7 kB of working data, as NNC reports it, and the chip has 32 kB of RAM; the linker says `.bss` does not fit. Use the NPU build, which needs 26.2 kB with a 3 kB stack. There is no CPU latency for this model on this board. Row: `kws_fit`, variant `ds-cnn-nnc-cpu-image`.

### Does the MLPerf Tiny ResNet-8 image model fit the MSPM0G5187?

No. As NNC reports them, the NPU build needs 134.9 kB of read-only data (flash is 128 kB) and 86.5 kB of working data (RAM is 32 kB); the CPU build needs 81.0 kB of flash and 106.1 kB of RAM. Image classification was not run on this board. Row: `ic_fit`.

### The drop detector's console prints `ERR HEIGHT 8.0 to 12.0 inches`. What do I send?

A height inside the stored range, for example `SET HEIGHT 10`. The setting accepts 8 to 12 in only (`mspm0g5187/drop-detector/README.md`).

### I dropped the boards and the drop detector's record shows no events. Why?

The gate needs three samples in a row with every axis inside plus or minus 0.4 g, and the record had none. The first record here, with the stack hung from a cord and tilted at rest, gave 0 events; a swing, the tilt and the sensor's 50 Hz filter are the suspects, and none was tested. A second record, held flat and dropped onto cloth, gave nine events (rows `dd_gate_events` in `data/results/mspm0g5187.csv`). Hold the stack flat before the drop.

### The NPU never finishes an inference after a wake from STANDBY1. What is missing?

The NPU re-init. The NPU was not ready after the wake in 20 of 20 wakes, and one inference started without the re-init did not finish in 100 ms; with it (20.6 us at 32 MHz) the output was the same in 20 of 20 (row `dd_npu_reinit_us`, `after-standby1-wake-32mhz`).

## Sensors BoosterPack

### The Sensors BoosterPack (BP-BASSENSORSMKII) is stacked on the LP-MSPM0G5187 and the demo prints `scan=none`. Is the pin map wrong?

No. The kit's I2C is on header pins 9 (PA9, clock) and 10 (PA8, data), as TI's board file for the LP-MSPM0G5187 says. `scan=none` with every sensor `none` was the stack on 2026-10-09: the same board found 0x40 and 0x44 on 2026-10-10 after the BoosterPack was reseated, with the same pins and bus settings, so the seating is the inferred cause. First unplug the USB cable, press the BoosterPack straight down until its pin 1 (marked 3V3 on the BoosterPack) sits in the kit's J1 pin 1, and plug in again. A seated stack prints `scan=40,44` within a second of starting the demo (the output is on `/dev/cu.usbmodem<probe serial>1` at 115200). The demo programs switch the sensors on for you; in your own code set PB22 (pin 6) low for the humidity sensor and PA15 (pin 27) high for the light sensor. Only header rows J1 and J3 have pins on this LaunchPad, so BoosterPack pins 1 to 10 and 21 to 30 are connected and the two LEDs (pins 39 and 40) and the motion sensor's second interrupt (pin 13) are not. The `err=` count at the end of each line grows by one for every failed read: 3 a second with the TMP117 and the motion sensor missing, 5 a second when nothing answers. One more way to get the same `scan=none`, with `drv=0.000V`: a second call to `SYSCFG_DL_GPIO_init` (run of 2026-10-10), which writes the pins' initial values and switches every sensor off again; set the power pins after the last init call. Seen 2026-10-10, board Rev. A.

### An I2C read on the LP-MSPM0G5187 ends in `HAL_TIMEOUT`, then every later I2C call times out, even after a reflash. What is wrong?

Pass `DL_I2CC_ACK_DISABLE` in the `DL_I2CC_startTransferAdvanced` write that comes before a `DL_I2CC_startTransfer` read. With `DL_I2CC_ACK_ENABLE`, the controller's ACK bit stays set and the read acknowledges its last byte. The sensor then sends one more byte, and if that byte starts with a 0 bit, the sensor holds SDA low. A reflash does not help, because the sensor keeps its power. To free the bus, clock SCL by hand until SDA goes high and send a STOP, as in the next entry. Do not copy `recover()` from the test program [`diag.c`](../portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/i2c-ack-2026-12-31/diag.c): after its nine clocks it pulls SDA low while SCL stays high, so its last step sends no clock and is not a full STOP. Run on 2026-12-31 (TI Arm Clang, MSPM0 SDK 2.11.00.07). Seen on the BP-BASSENSORSMKII Sensors BoosterPack at 100 kHz: reading register 0xFE of its HDC2080 sensor stuck the bus, and reading 0xFC did not. In MSPM0 SDK 2.11.00.07 the comments on the two `DL_I2CC_ACK` values in `dl_unicommi2cc.h` are swapped, and the register header `hw_unicommi2cc.h` is right. The STM32 HAL layer and the G5187 port of the part drivers (`portability/parts/port/part_port_mspm0g5187.c`) carry the fix, run on 2026-12-31 with TI Arm Clang 5.1.1.LTS; see [the before and after logs](../portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/i2c-ack-2026-12-31/README.md). On MSPM0 chips that use the `DL_I2C` driver, such as the MSPM0G3507, `DL_I2C_startControllerTransfer` also leaves the ACK bit as it was, by the SDK source. The STM32 HAL, FSP and MCUXpresso layers here for those chips have the same change and have not run with a sensor.

### My I2C bus is stuck after a reset and SDA stays low. What clears it?

Clock SCL by hand until SDA goes high, then send a STOP that takes SCL low first. The sensor kept its power and is waiting for clocks, so a reflash does not help. Switch SDA and SCL to GPIO and only pull a line low or release it. Then:

1. While SDA reads low, give SCL one pulse. Stop after 18 pulses.
2. When SDA reads high, pull SCL low, pull SDA low, release SCL, release SDA.
3. Read both lines. If the sensor pulled SDA low again, go back to step 1.
4. Give the pins back to I2C, reset the controller and write the sensor's settings again.

A function written this way passed 20 of 20 tries in each of seven stuck states on an LP-MSPM0G5187 with an HDC2080 and an OPT3001 at 100 kHz. A pass meant a correct device ID, a new reading and an unchanged test register. The same function with its clock pulses removed passed 0 of 20 in all seven.

| The sensor was | Nothing, or reset of the I2C block | Nine clocks | Nine clocks and a STOP | The steps above |
|---|---|---|---|---|
| Sending a 0 bit (three HDC2080 cases, two OPT3001 cases) | 0 of 20 | 20 of 20 | 20 of 20 | 20 of 20 |
| Acknowledging its address | 0 of 20 | 0 of 20 | 20 of 20 | 20 of 20 |
| Acknowledging a register byte | 0 of 20 | 0 of 20 | 0 of 20, and the register was written 0xFF | 20 of 20 |

So do not count clocks blindly. With SCL low and staying low, the controller may be the holder: reset it first. An unfinished transfer left it that way, and a controller reset freed the line 20 of 20.

Switching the sensor's supply off works only if it stays off long enough: the HDC2080 kept its registers after 1 s off and restarted after 3 s. Holding SCL low for 35 ms released the OPT3001 (its data sheet gives a 28 ms timeout). For the HDC2080 it did no more than the one clock edge. One board, one sensor of each kind, room temperature, 2026-12-31, TI Arm Clang, MSPM0 SDK 2.11.00.07 (`docs/research/forum-queue/evidence/2026-12-31-mspm0-i2c-stuck/how.md`).

### How often does a reset in the middle of an I2C transfer leave the bus stuck?

Often enough to run the clock-out steps at every start. On an LP-MSPM0G5187 with an HDC2080 (2026-12-31, TI Arm Clang, MSPM0 SDK 2.11.00.07), 100 MCU resets at varied points of one transfer left SDA low in 26 (1-byte read), 18 to 25 (2-byte read) and 9 (2-byte write), over two runs. One ordinary read, then the clock-out steps where SDA was still low, left the sensor answering after every reset. The steps were still needed in 12 (1-byte read), 9 to 16 (2-byte read) and 0 (write) of those 100. The steps are in the entry "My I2C bus is stuck after a reset and SDA stays low". In 2 of 100 resets inside a write, the register ended with a value that was neither the old nor the new one, so write the sensor's settings again after a reset (`docs/research/forum-queue/evidence/2026-12-31-mspm0-i2c-stuck/how.md`, `logs/reset-run1.log`, `reset-run2.log`).

### The Sensors BoosterPack's TMP117 prints `tmp117=none` on the LP-MSPM0G5187, with the ribbon cable in. The other sensors read

The TMP117 sits on the break-away strip and is joined to the rest of the board only by the flat cable that ships loose in the box. TI's user guide (SLAU829, section 2.1.4) says the metal contacts face down in the connector and the black tab faces up; the demo already drives J3 pin 28 (PA12) high to power it. On 2026-10-10 every fit that could be tried left 0x48 silent: one way round broke the bus (next entry), the other left the bus healthy and silent, also with 3.3 V wired from pin 1 to pin 28. The cause was not found. A second cable, or the BoosterPack on another LaunchPad, would tell a bad cable from a bad strip.

### After the Sensors BoosterPack's flat cable is plugged in, an I2C scan shows every address from 08 to 77, and the humidity and light sensors no longer answer

The cable is in end for end. The two sockets number their pins in opposite order (SLAU829 Figure 9: J5 has V+, GND, SDA, SCL, ALERT, J6 has ALERT, SCL, SDA, GND, V+), and the cable is symmetric, so one way round connects the clock line to ground. Unplug USB, take the cable out, and the scan returns to `40,44`. Turn it end for end, push both ends in until they stop and press both latches flat before plugging USB back in. The reader keeps driving the sensor power pin until it is reset, so halt it first if you see this. Seen twice on 2026-10-10; the program recovered each time with no damage.

### The Sensors BoosterPack's motion sensor (BMI160) prints `bmi=none` on the LP-MSPM0G5187, with the humidity and light sensors reading on the same bus

Cause not found. The schematic in SLAU829 puts the BMI160 straight on 3V3 with its chip-select tied high, so it should answer at I2C address 0x69 whenever the humidity sensor at 0x40 does. On 2026-10-10 it answered on no scan in three runs, with the I2C controller at 100 kHz and with the lines driven by software; the third run had an I2C bus recovery at startup (nine clock pulses, then a stop) and read the same. A 2024 TI forum thread (sensors forum 1430282) reports the same silence at 0x69 on another LaunchPad and closed without a cause. A photo of the bench board on 2026-10-10 shows both the BMI160 and the BMM150 fitted in their marked boxes, so a missing part is ruled out there. Things to check: whether the BMI160 answers on another LaunchPad, and whether the ribbon cable or the break-away strip changes anything (the cable was out in every run). The light-driven occupancy demo (`occ_live.c`) is not wired to the motion sensor.

### The humidity, light or magnet sensor, or the TMP117, on the Sensors BoosterPack never answers on the LP-MSPM0G5187. Do the power pins matter?

Four sensors on the BP-BASSENSORSMKII are powered through header pins, so they stay silent until your program sets them. Set pin 6 (PB22) low for the HDC2080 humidity sensor, pin 24 (PB15) low for the DRV5055 magnet sensor, pin 27 (PA15) high for the OPT3001 light sensor and pin 28 (PA12) high for the TMP117. The motion sensor and compass are always powered, so they do not need these pins. Wait about 10 ms after setting the pins before the first scan. The demo programs do all four.

### The magnet sensor on the Sensors BoosterPack reads 1.64 V with no magnet, not exactly 1.65 V. Is it broken?

No. The DRV5055A4's data sheet (SBAS640C) lets its resting output sit anywhere from 1.59 to 1.71 V at 3.3 V, about 8 mT either side of center at 7.5 mV per mT, so a magnet test must be read against the same chip's own resting value. The computed voltage also assumes the ADC's reference is exactly 3.3 V, which was not measured.

### Which accuracy figures apply to the sensors on the Sensors BoosterPack?

The data sheets', at the conditions they name. No reference instrument was used, so none of the readings tests a sensor's accuracy. Each figure is in the sheet for that part, with its conditions. The light sensor's sheet gives no accuracy figure at room-light levels (about 300 lux), only at 2000 lux.

## CC1407P sub-GHz radio

### The CC1407P radio answers the LP-MSPM0G5187 but every reply is a checksum error (`04 02 f0 00`). What is wrong?

The data line into the radio is not connected, so the radio reads every message as noise. The radio's own replies arrive fine, which is why it looks half-working. Check that the wire from J20 PB8 sits in radio pin 15 (PICO), the 6th socket from the top of the radio's right outer row; on the bench it was one socket high, in pin 16. A quick test: `mspm0g5187/radio/mosi.c` forces PB8 high, then low; if the radio's reply does not change, the line is open. Wiring, found 2026-10-10. Details: [radio README](radio/README.md).

### Holding the CC1407P's reset pin low does not stop it answering, and its interrupt never fires. Why?

The reset and interrupt wires are not in radio pins 36 and 23. Both sit in the radio's inner rows, which are easy to miss when the other six wires use the outer rows. `mspm0g5187/radio/diag.c` holds each candidate pin low for 200 ms and talks to the radio while it is held: a radio truly in reset cannot answer. Wiring, 2026-10-10.

### Why can't a BoosterPack with SPI stack on the LP-MSPM0G5187?

Wire it instead: the 2x4 header J20 by the microSD slot carries a whole SPI port. The LaunchPad has header pins on its J1 and J3 rows only (BoosterPack pins 1 to 10 and 21 to 30). SPI data, chip select and the pins above 30 are on J2 and J4, which have no pins fitted. The CC1407P radio goes on eight wires instead: six to the 2x4 header J20 by the microSD slot, which carries a whole SPI (UC3 on PB6 to PB9), and power and ground to J1 and J3 pins that pass up through the Sensors BoosterPack. The user guide's header drawing (SLAU967, Figure 2-3) shows all four rows; the board ships with pins on two. Wiring table: [radio README](radio/README.md#wiring).

### What antenna does the BP-CC1407P-9-FE radio need, and can it be used outside North America?

A 915 MHz antenna with an SMA plug, screwed onto the radio's SMA socket before it transmits. TI's user guide (SWRU633) lists none in the kit; the bench unit's came in the box. The -9 board is the 902 to 928 MHz variant (US FCC and Japan ARIB), with a filter for that band on the receive side (SWRU633 section 1.2 and its parts list); TI also lists a -8 variant (BP-CC1407P-8-FE); check its product page for the band before buying for another region. Check your local rules before transmitting.

### The CC1407P sends on one protocol, then every transmit on another ends with status 0x8A. Why?

Reset the radio between protocols: close and reopen TI's host driver, which pulses RESET_N and takes about 50 ms. The radio appears to keep the image of its first transmit since its last reset (suspected; the logs show only that a reset cures it), so a change of modem (FSK, OFDM, O-QPSK) or RF mode fails with 0x8A, "unknown operation". Storing the device config with the new RF mode, or calling `TRX_Host_utilSetRfMode`, did not switch it on firmware 3.0.0.25. In the run without resets, the five profiles that needed one were the first OFDM, the first 2-GFSK, the 9.6 kbps 2-GFSK, O-QPSK and XLR. With a reset before each one, all 23 of TI's profiles sent 345 of 345 packets ([radio README](radio/README.md#every-protocol-the-radio-has)).

### After a few profile changes, the CC1407P's `storeConfig` never completes. What stopped it?

Probably its configuration storage filling up. It took four persisted copies of a 1,776-byte Wi-SUN config. The fifth persist returned in 1 ms instead of 13; from the sixth on, the store's completion event had not arrived after 5 s, while packets still went out on the last config. Its capacity in bytes is not measured, so smaller configs may fit more. Call `TRX_Host_eraseNv` before storing a new set, then store the front-end config again: that worked in the 23-profile run, which erases at every reset; erase alone was not tested.

### 200-byte packets to the CC1407P come back `TRX_Host_No_Resources`, but 20-byte ones go. Why?

Suspected: a config that is stored but not persisted keeps holding the radio's buffer space. The run shows refusals without the persist and none with it. Persist each config right after storing it; then 200-byte packets went on the first try on all 23 profiles.

### TI's driver header says carrier sense is "not functional". Does listen-before-talk work on the CC1407P?

At low thresholds it answered correctly here. On radio firmware 3.0.0.25, `TRX_RadioCommand_CarrierSense` in energy mode returned idle (0x11) and busy (0x12) as expected at noise-floor thresholds, and busy at -60 dBm while a nearby CC1354P10 transmitted, idle again after. At -10 dBm it read idle, as expected for a signal near -19 dBm; at -30 dBm it also read idle, which is not explained. Test it on your board before you rely on it. `radio_lab.c` has the command set-up (`C`).

### Wi-SUN FSK mode 4a or 5 between the CC1407P and a CC1354P10 loses packets. Is the link bad?

Not as far as the runs show. In two runs the CC1354P10 received 20 of 20 from the CC1407P in every Wi-SUN FSK mode, but the CC1407P received 14 and 16 of 20 in mode 4a and 6 of 20 twice in mode 5 from the CC1354P10, which reported every send as done. Packets were 20 of 20 both ways in modes 1a, 1b, 2a, 2b, 3 and 4b; pings were partial at 2a, 2b, 4a and 5. Use 1a, 1b, 3 or 4b between these two chips until the cause is known.

### The CC1407P's XLR and a CC1354P10's SimpleLink Long Range do not exchange packets. Should they?

No TI document pairs them. The CC1407P decoded the header 7 and 16 times from the CC1354P10's 5 and 2.5 kbps settings but passed no checksum, and the CC1354P10 decoded nothing from XLR. For long range between these two chips, use a pair that interoperated, such as Wi-SUN FSK 1a at 50 kbps.

### Pings from the CC1407P to a CC1354P10 come back at 50 kbps but not at faster modes. Why?

Most likely the answer arrives before the CC1407P's receive is running. When `radio_lab.c` started the receive with a host command after each ping, only the 50 kbps modes got answers. With TI's command chaining (the transmit in slot 0 chains to the receive in slot 1 on the radio), every mode answered, though 2a, 2b, 4a and 5 only partly. `radio_lab.c`'s `G` command shows the chaining.

## Walkie-talkie

### One message sent to the radio board did not show up. Why?

Not known for sure. In the house demo, 7 of 8 parent messages reached the LP-MSPM0G5187 ([radio-demos.json](../site/data/radio-demos.json)). The board listens for 80 ms between its own sends (sensor checks and a heartbeat every second), so a message that arrives while it is sending can be missed. Send important messages twice, or have the board answer each one so the sender can retry.

### The walkie-talkie recording has a short gap about 2.4 seconds in. Was it the radio?

No: the radio delivered all 122 voice frames with good checksums. One frame was cut to 123 of its 205 bytes on the USB serial line into the sending board, before it was sent, so 40 ms of audio is missing. Pace the frames into the sender, or have it check each frame's length before sending.

### Can the walkie-talkie work both ways on this board?

Not as wired here. The LP-MSPM0G5187's microphone sends its audio on PB10 and PB11, which carry the radio's reset and interrupt wires, and neither board has a speaker. Two-way voice needs the radio on other pins, a speaker amplifier, and a second CC1407P.

## Alarm listener

### The alarm listener's capture or detect image hears nothing: the microphone level stays at the floor. Is the microphone dead?

Probably not: check what is on PB10 and PB11. Those pins are the microphone's I2S clock lines (the PCM1809's WCLK and BCLK). If the BP-CC1407P radio is wired to header J20, its reset and interrupt wires sit on the same two pins and the microphone reads zeros. With them off, a 995 Hz tone came through clean and a quiet room read -79.6 dBFS. Put the wires back to use the radio again.

### The alarm listener prints `LEARN FAILED: no smoke or CO pattern heard in 45 s`. What now?

Sound the alarm longer, or move the board closer. After S2 the board waits up to 45 s for four inferences in a row that hear the smoke (temporal-3) or CO (temporal-4) pattern ([detect.h](alarm/detect.h)). One inference covers the last 8.3 s, so a test button held for under about 10 s may not be enough. An alarm whose pattern is not the US standard one (NFPA 72) will not be learned at all. The learn runs used alarm sound sent over USB.

### The alarm listener prints `IGNORED ... too quiet to be the alarm beside me` when an alarm sounds. Why?

The board is farther from the alarm, or more muffled, than when it learned. It ignores a learned pattern more than 10 dB quieter than the level it stored, so that the same alarm on a TV across the room does not count. Learn again with the board where it will stay: press S2, then the alarm's test button. Hold S2 for 5 s to forget (`FORGOT: generic mode`).

### The alarm listener printed `LEARNED ... saved`, but after a reset it is not learned, or the board stops at boot. What happened?

That was a bug in an early build, now fixed. The record was written to the data flash at 0x41D00000 as two 64-bit writes; the second write fails, and a later 128-bit write left a half-written record that stopped the board at boot. The current code writes one 64-bit word. If an old image left a bad record, erase that sector (OpenOCD or UniFlash) and flash the current image.

## Examples retargeted from another chip

### A DriverLib example retargeted from the LP-MSPM0G3519 fails with `use of undeclared identifier 'UART0'` (or `SPI1`, `I2C2`, `GPIOC` in the generated file). Is the example unportable?

Not for that reason. Delete `ti_msp_dl_config.c` and `ti_msp_dl_config.h` from the example folder (the copies next to the `.c`, not the ones in `ticlang/`) and build again. TI's examples ship a generated config beside the source; the source includes that G3519 copy before the file SysConfig writes for the G5187. With the copies deleted 79 of 122 `driverlib` examples built, against 64 with them, and `uart_rw_multibyte_fifo_poll` and the SPI examples among the new ones (SysConfig 1.28.0, 2026-10-24).

### A retargeted DMA example (`dma_block_transfer`, `dma_fill_data`, `dma_table_transfer`) never reaches its breakpoint, though `gDstData` holds the right words. Why?

SysConfig put the transfer on DMA channel 1 and the example's interrupt handler only handles channel 0, so the done flag never sets. Keep `DMA.associatedChannels[0].peripheral.$assign = "DMA_CH0"` in the `.syscfg` when you unlock pin assignments, or check `DMA_CH0_CHAN_ID` in the generated header is 0. The native G5187 build of the same example passes (`gVerifyResult` 1).

### After flashing a TI Drivers example retargeted from another chip the debugger says "Connection to MSPM0 core failed". How do I get the board back?

The example's `device_linker.cmd` still describes the G3519 (512 kB flash, RAM at 0x20200000 and 0x20210000), so the stack top is outside the G5187's 32 kB and the chip faults in a reset loop. Hold the core in reset with TI's wait-for-debug sequence on the power access port, catch the first instruction, then program your backup (`program backup-flash.bin 0x0 verify`). The sequence is the same one as in the [LP-MSPM0C1104 FAQ](../mspm0c1104/FAQ.md), with this chip's addresses; it brought the board back twice with main and data flash read back equal to the backup (2026-10-24). Check the stack top (`SP` in the vector table) of any retargeted image before you flash it.

### ST HAL code on the LP-MSPM0G5187 reads the wrong pin, or `HAL_ADC_ConfigChannel` returns `HAL_ERROR` for `ADC_CHANNEL_12`. Which pin does each ST ADC channel use?

ST channels 0 to 11 are PA25, PB25, PB24, PA22, PB19, PB18, PB17, PA16, PA15, PA14, PA13 and PA12, in that order (chip ADC channels 2, 4, 5, 7, 9, 10, 11, 14, 15, 16, 17 and 18). The table with header pins is in the ST HAL layer's peripherals page. ST's channel numbers are not the chip's, and PA27 to PA24 as ST channels 0 to 3 are the LP-MSPM0G3507's. ST channels 12 and up, `ADC_CHANNEL_VREFINT` and `ADC_CHANNEL_VBAT` return `HAL_ERROR`. With the pin's internal pull-up on, ST channels 1 to 11 read 4094 or 4095 and with the pull-down on 0, in 3 of 3 sweeps (`portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/adc_pull_probe-run1.log` to `-run3.log`); ST channel 0 (PA25, J1 pin 2) reads about 3925 and 190, so a part on the board loads it. J2 has no pins fitted, so ST channels 2, 3, 4 and 6 need a header soldered on. The temperature sensor is chip channel 29 and reads about 828 (0.67 V of 3.3 V).

### An ST HAL ADC program on the LP-MSPM0G5187 converts once after power-up, or once per start, and then never again. Why?

The converter's enable bit clears itself when a single sequence finishes, and the first conversion after power-up completes only after about 2 ms. Set the enable bit (`DL_ADC12_enableConversions`) again before every software start and wait about 2 ms after `DL_ADC12_enablePower` before the first one; for a timer-triggered sequence set it again from the end-of-sequence interrupt, or the first timer event converts and the rest find the ADC disabled. The ST layer does this in `stm32_hal_adc_g5187.inc`. With it, the self-test counted 62 and 125 DMA callbacks in 2001 ms at 1 kHz and 2 kHz timer triggers, 62 and 125 expected (`portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/selftest_adc3-run1.log`, rows T30 and T31, 1 log).

### ST's `ADC_SingleConversion_TriggerTimer_DMA` runs at a different rate on the LP-MSPM0G5187 than on the Nucleo. Is the timer wrong?

No. ST's example sets prescaler 1 and period 39999 for a 64 MHz clock (800 Hz); this board's clock is 32 MHz, so the same numbers give 400 Hz and the 64-sample buffer completes every 160 ms (`portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/st_adc_timer_dma-run1.log`: 88 gaps averaging 160 ms, 1 log).

### An ST analog watchdog never fires on the LP-MSPM0G5187, or ST's thresholds come out as 0.

In an older build of the layer `__LL_ADC_DIGITAL_SCALE` and `__LL_ADC_CALC_DATA_TO_VOLTAGE` were stubs that returned 0, so ST's example computed both thresholds as 0. Fixed on 2026-12-08: `LL_ADC_RESOLUTION_12B` is 12 (the number of bits) and the scale is `(1 << bits) - 1`. The window comparator flags a result above the high threshold or below the low one only; a result equal to a threshold is inside (self-test T27: 0 flagged at either limit, 8 of 8 above and 8 of 8 below, `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/selftest_adc3-run1.log`, 1 log).

### ST's `ADC_AnalogWatchdog` fires with nothing wired to its pin. Is the watchdog broken?

No: a floating pin reads outside the window. With ST channel 4 (PB19, J2 pin 14) floating, ST's out-of-window callback ran after each of 5 presses (`portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/st_adc_awd_float-run1.log`), although ST's window is 511 to 2559 of 4095; the reading was not recorded, so the reason is a guess. Hold the pin with a pull (`-DFR_ADC_BENCH_PULL_UP` or `-DFR_ADC_BENCH_PULL_DOWN`) or wire a source. Held by either pull, the callback ran after each of 5 presses (`st_adc_awd_up-run1.log`, `st_adc_awd_down-run1.log`, 1 log each).

### ST's `ADC_MultiChannelSingleConversion` prints nothing on the LP-MSPM0G5187. Is it running?

It stops in ST's `Error_Handler` before the console is open. The example configures `ADC_CHANNEL_VREFINT`, which this chip's ADC has no input for, so `HAL_ADC_ConfigChannel` returns `HAL_ERROR`. The log shows no output from the image (`portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/st_adc_multichannel-run1.log`); a debugger read put the program counter in `BSP_LED_On`, called from `main` (the inlined `Error_Handler`; the read was not saved). Use the temperature channel or an external pin.

### An ST example that sets `ADC_SAMPLINGTIME_COMMON_1` converts very slowly on the LP-MSPM0G5187.

ST's sample-time names are large made-up numbers in the layer (0x41B9 and the like), and an older layer build wrote them to the converter's sample-time register as a count of ADC clocks: about 16,000 clocks, which is several milliseconds per conversion at this ADC clock (calculated, not timed). Fixed on 2026-12-08: names from 0x4000 up give the 500-clock default, and a plain number below that is still a clock count. The timer example then converts at its timer's rate (`portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/st_adc_timer_dma-run1.log`).

### ST's `HAL_DAC_*` calls return `HAL_ERROR` on the LP-MSPM0G5187. Does the chip have a DAC?

Not a DAC12, but the comparator COMP0 has an 8-bit DAC that can drive pad PA11 (J4 pin 33). SysConfig's device data lists `COMP0.DAC_OUT` on PA11, and the layer now maps `HAL_DAC_*` to it: 256 steps, ST's 12-bit values divided by 16. PA11 is also the backchannel UART's receive line, so take the J101 receive shunt off before you wire it to anything. This builds and has not run: the pad voltage was not measured, and the self-test checks for it (a code read-back and a wire from J4 pin 33 to J2 pin 14) have not run.

### A UNICOMM-based ST I2C or SPI program on the LP-MSPM0G5187 uses the wrong pins.

ST's `I2C1` to `I2C4` are the UNICOMM block UC1 (PA8 SDA, PA9 SCL: J1 pins 10 and 9) and ST's `SPI1` to `SPI4` are UC3 (PB9 SCLK, PB8 PICO, PB7 POCI: header J20). Controller mode only. See the layer's peripherals page; self-test T7 and T8 ran on these pins in 3 of 3 logs (`portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/selftest_unicomm-run1.log` to `-run3.log`).

### ST examples that use the DAC print one character a second on the LP-MSPM0G5187 and look hung. Why?

The layer's DAC drives PA11, which is also the backchannel UART's receive line, so the receive line sits at a mid level and the UART's BUSY flag never clears. `HAL_UART_Transmit` waited for BUSY after the last byte (ST waits for transmit complete) and gave up after its 1000 ms timeout, one character at a time: ST's ADC_AnalogWatchdog, ADC_SingleConversion_TriggerSW_IT and TriggerTimer_DMA printed nothing useful in 3 of 3 logs (`st_adc_singleconv_it-before-uartfix-run1.log`). The layer now waits for the end-of-transmission flag instead (bounded once the FIFO is empty), and the same examples print normally in 3 of 3 logs (`st_adc_singleconv_it-run1.log` to `-run3.log`). Taking the J101 receive shunt off also clears it.

### ST's ADC_SingleConversion_TriggerTimer_DMA runs at 700 Hz on the LP-MSPM0G5187, not the 800 Hz of a 64 MHz Nucleo. Is the timer wrong?

No. ST's own `SystemClock_Config` in that example asks for 56 MHz (HSI 16 MHz, M4, N70, R5), so its timer (prescaler 1, period 39999) is 700 Hz and 64 samples take 91 ms. The layer now moves the real clock to 56 MHz, which the chip's PLL does exactly, and the timer follows: 90 ms, 91 ms and 90 ms between LED pairs in 3 logs (`st_adc_timer_dma-run1.log` to `-run3.log`), against 159 ms (400 Hz) before the clock layer.

### Does ST's own clock set-up run unchanged on the LP-MSPM0G5187?

 Yes. ST's LL `RCC_UseHSI_PLLasSystemClock` (56 MHz) and the STM32CubeF4 `RCC_ClockConfig` (asks 100 MHz, gets the chip's 80 MHz) reached their main loop in 3 of 3 runs each: the debugger showed the real MCLK at 56 and 80 MHz and the LED output toggling (`st_rcc_ll_pll-run1.state`, `st_rcc_clockconfig_f4-run1.state`). The layer's own clock self-test passed 18 of 20 rows in 3 of 3 logs, with the measured clock within 0.4 percent of the request (`selftest_clock-run1.log`). One row fails: see the next entry.

### After ST's 64 MHz clock set-up the SPI runs at 16 Mbit/s instead of the 1 Mbit/s ST asked for. Why?

Two causes, both fixed in the layer on 2026-12-08. First, at a CPU clock above 32 MHz the mode write inside `DL_SPI_enablePower` is lost, so the UC3 block stayed a UART: the SPI divider (SCR) and every other SPI register read 0 and took no writes (`logs/mspm0g5187/selftest_clock-run1.log` row C10: divider register 0). The layer now writes the mode again after the power-up delay and reads it back. Second, with the divider writable, the block's clock is MCLK (64 MHz), not ULPCLK (32 MHz): on the ULPCLK model the register held 15 and the rate read 1.67 Mbit/s. With the MCLK model the register holds 31 and row C10 reads about 0.88 Mbit/s (software gaps between bytes) in the window (`logs/mspm0g5187/selftest_clock-postfix-run1.log` to `-run3.log`). If you see zeros in a UNICOMM block's registers right after power-up, write its mode again after a short delay.

### A log of an ST example shows two start lines, or a start line before the example started. Did the board reboot?

No. The capture opens before the flash (so a program that prints once at boot is not missed), and the first lines of every log are the image that was on the board before. In `st_adc_awd_down-run1.log` to `-run3.log` the lines at 0.4 to 1.3 s are the previous example; the run is the lines after the `# flash finished` line that `run.sh` now writes (logs made before 2026-12-08 have no such line: the run starts at the first line after the flash, about 30 s in).

### A program that uses the SysConfig-generated clock hangs in `HAL_Delay` after a build with 10 or more objects.

The SDK startup file's weak `SysTick_Handler` won over the layer's weak one because the link line sorted `o10.o` before `o2.o`; `HAL_IncTick` was not linked and the tick never counted. `build.sh` links in build order now, and `HAL_InitTick` returns `HAL_ERROR` if the vector is the startup default. Logs made between the 2026-12-08 merge and this fix are not valid.

### A CubeMX pin map made by ioc2ti.py faults the program on a multi-pin `HAL_GPIO_WritePin`.

ST writes several pins in one call (`GPIO_PIN_0|GPIO_PIN_1`), and the first hook moved only single pins, so the call used a marker address for port C and the program hard-faulted. The layer now splits a multi-pin mask when built with `-DFR_ST_PINMAP`. ST's TIM_OCInactive then drove its four outputs on the pins the tool chose (PB25, PB19, PB23, PA29: output enable 0x02880000 and 0x20000000, bits high, in 8 of 8 samples, `st_cmx_oc-run1.pins`). The hook covers the HAL GPIO calls; ST's LL GPIO calls still drive the ST pin number (PA5 toggled, not the chosen PA0).

### The DLMS/COSEM meter on the LP-MSPM0G5187: low authentication gets no answer, and every clock write lands 5 hours late.

 Two causes, both fixed (the first by the build flag, the second by `ports/dlms-cosem-st/board/utc_mktime.c`, linked by `build_mspm0.sh` since 2026-12-08). (1) The normal build has no demo keys, so only the public association answers until a key page is provisioned; build with `-DMETER_DEMO_KEYS` for the test. (2) The stack converts clock values with `mktime`, and TI's libc applies US Central time, which moved each clock write by 5 hours; a UTC `__mktime64` in the program fixes it. Any ported code that keeps time through `mktime` has the same trap. With both, 35 of 35 checks passed in 3 of 3 runs, and after a debugger reset the energy register, the profile and the invocation counter were kept (`dlms-board-run1.log` to `-run3.log`, `-step2.log`). The invocation counter lives in the store, so a second client run with the same starting counter is refused unless the store page is erased first.

### ST's UART_Printf on the LP-MSPM0G5187 prints nothing at 9600 baud: the line is going out at 19200.

ULPCLK is half of MCLK only while MCLK runs from the PLL or another high-speed source; on SYSOSC it equals MCLK. The layer halved ULPCLK whenever the UDIV field said so and worked the baud divisor out for 16 MHz while the UART ran at 32 MHz, so 9600 baud left the pin at 19200. A console at 9600 with odd parity showed nothing or one stray byte; at 19200 ST's line read cleanly after 3 of 3 resets. Sources: MSPM0 G-series technical reference manual SLAU846G, section 2.3.2.3 (the divider is off while MCLK runs from SYSOSC or LFCLK), and the MSPM0G5187 data sheet SLVSJB5B, section 8.22.1, Table 8-11 (UC0 and UC1 run from ULPCLK, UC2 and UC3 from MCLK). The board agrees with both: with MCLK on SYSOSC at 32 MHz, with the UDIV field set on SYSOSC, and on the PLL at 80 MHz with ULPCLK at 40 MHz, the console (UC0), an SPI transfer and an I2C address probe were right in 3 of 3 runs. A second fault hid behind the first: ST's `SystemClock_Config` does not clear its `RCC_OscInitTypeDef`, and the layer read PLL fields an STM32F4 never sets; it now skips them when the build names an F4 device. Fixed 2026-12-12: ST's line prints at 9600 in 3 of 3 runs. If a UART is silent after a clock change, try the console at twice and half the baud before suspecting pins. Not measured: a UART on UC3. Logs: `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/unicomm-clk-states-2026-12-12/RESULT.txt`, `portability/shim/stm32hal_on_mspm0/logs/mspm0g5187/uart-printf-clkmodel-2026-12-12/`.

### Class B self test on the LP-MSPM0G5187: the watchdog test resets the chip every 36 ms for ever.

The watchdog reset is a boot reset: it clears SRAM and the four shutdown-storage bytes, so the test never saw its marker and armed the watchdog again at every boot. Keep the marker in a flash page (in `portability/classb-selftest/port/stl_port_mspm0.c` since 2026-12-08; the patch it came from is `logs/mspm0g5187/metering/classb-fixes.patch`); S1 to S10 then passed in 3 of 3 logs (`classb-board-run1.log` to `-run3.log`). To get out of the loop without an erase, run `tools/recovery/mspm0_reconnect.sh`, then flash an image that does not arm the watchdog. Also: on the first boot right after `frl flash` the CRC over the first 8 kB read differently from every later boot (1BB99BA4 against 071A5348, which matches the debugger's dump); reset once before learning the CRC.

### The `frl port` report says "Will not work as written" for an ST UART, I2C or SPI instance on the LP-MSPM0G5187

 The report line reads `Will not work as written: <instance> got no pins on this board (see Not mapped), so its Init call returns an error.`, followed by the reason the pin step gave: `<instance> could not be placed: a UNICOMM block is one UART, I2C bus or SPI bus, MSPM0G5187 has 4 (UC0, UC1, UC2, UC3), and a UART can use UC0, UC1, UC3` plus which blocks other instances hold or that the free block has no free pads for the roles together. The chip has four UNICOMM blocks and each is one UART, one I2C controller or one SPI at a time, so a project fits at most three UARTs, two I2C buses, two SPI buses and four instances in all (UC0 and UC1 take UART or I2C, UC2 SPI, UC3 UART or SPI). The warning goes away when every instance is placed; for the one it names, the Init call returns `HAL_ERROR`, so the project has to use fewer instances. Timers and ADC channels have no routes on this board, so they are not covered by this check. Sources: `portability/shim/stm32hal_on_mspm0/port/frl_port.py` and `portability/shim/stm32hal_on_mspm0/cubemx/ioc2ti.py` (the wording), `portability/shim/stm32hal_on_mspm0/PERIPHERALS-mspm0g5187.md` (the block table). The routes ran on the board with 7 of 7 checks in 3 runs (2026-12-11).

## Serial update with rollback

All of these are from the update port in `ports/uart-update-mspm0/` ([README](../ports/uart-update-mspm0/README.md)).

### How do I update firmware over the serial port on the LP-MSPM0G5187 without NONMAIN writes or a button?

With an own bootloader and two slots in main flash; see `ports/uart-update-mspm0/README.md`. The vendor's secondary BSL and `boot_manager` examples register in NONMAIN.

### Can the LP-MSPM0G5187 refuse firmware that I did not sign?

Yes, in main flash only: the signed build of `ports/uart-update-mspm0` checks an LMS signature at the end of an update and at every start. It takes 104 to 133 ms for a 5 kB program and 250 to 270 ms for a 53 kB one, and it refused all 8 forged or replayed images tried (`ports/uart-update-mspm0/logs/signed/attack.txt`). Nothing in hardware protects the bootloader itself: a debugger or a faulty application can still replace it.

### My application stops at its first write to a "blank" flash sector, and at every start after that. Why?

The sector was programmed with 0xFF, not erased. A restored backup or a padded image writes 0xFF with its ECC code, so the next write leaves a word with an uncorrectable ECC error, and reading it raises an NMI (NMI status 0x10, failing address in DEDERRADDR; `ports/uart-update-mspm0/logs/signed/nmi/registers.txt`). Erase the sector before its first use.

### After a debugger SYSRESETREQ the LP-MSPM0G5187 prints nothing. Is the board dead?

The core may sit at program counter 0x1712 (the bootloader's default handler; cause suspected, not confirmed). Pulse the reset line with `xds110reset` (`ports/uart-update-mspm0/logs/reset-hunt-sysresetreq-1.txt`).

### The update bootloader never answers the host. What is wrong?

It listens for 50 ms after a reset (`BL_WINDOW_MS`); reset the board or send `U` to the application. A SysConfig UART block with `profile = "CONFIG_PROFILE_1"` generates `DL_UART_enableLoopbackMode` (`ports/uart-update-mspm0/logs/uart-profile-loopback.txt`); that is suspected to cause the missing answer, not run on a board.

### The update reset test reports no banner for a chip that is running. Why?

The AM13 host reader discards console text that arrives while it waits for a frame. Run through `host/mspm0_host.py` with `KEEP_CONSOLE=1`: 8 of 60 rounds were silent without it, 0 of 60 with it (`ports/uart-update-mspm0/logs/reset-in-write-small-no-keep.txt`, `ports/uart-update-mspm0/logs/reset-in-write-small-keep.txt`).

### The application prints `boot=last-resort`. What does it mean?

No image was allowed to run, so the highest valid one started. Suspected after a bootloader flash if the confirm log at 0x2000 was erased; not checked on this board.

### Is there a USB firmware update path on the LP-MSPM0G5187 that does not need a Windows program?

Yes: `ports/usb-dfu-g5187` builds a standard-DFU bootloader, and `dfu-util` 0.11 downloaded, refused bad files and read back images over USB, 78 of 78 checks in 3 runs. The proof log is `ports/usb-dfu-g5187/logs/dfu-proof-3runs.txt`.

## NONMAIN write protection

All of these are from the write-protection result in `ports/nonmain-mspm0g5187/` ([README](../ports/nonmain-mspm0g5187/README.md)); it is a result, not a recipe.

### DSLite prints `Sector 7 at address 0x1c00 erase failed` when I write the bootloader. Why?

The static write protection of sectors 0 to 7 may be on. The sector at 0x2000 still programmed (`ports/nonmain-mspm0g5187/logs/proof-3runs.txt`); the run's NONMAIN restore is in `ports/nonmain-mspm0g5187/logs/restore-write.txt`.

### `backup.py verify` says NONMAIN is `DIFFERENT` but main flash matches. Why?

NONMAIN holds a changed boot configuration. The same `DIFFERENT` line appeared in all 3 proof runs (`ports/nonmain-mspm0g5187/logs/proof-3runs.txt`).

## Connecting

### The board went silent after a flash write was stopped: `frl identify` says FRL-E008 (or FRL-E010), OpenOCD says error -615. Does it need unplugging?

No. Run `tools/recovery/mspm0_reconnect.sh mspm0g5187 <probe serial>`, then write the backup's main flash. The half-written image faults at boot and the chip resets in a loop; the debug port still answers. One DSLite connect (its "Connection to MSPM0 core failed" is expected) wakes the port for OpenOCD, and `tools/recovery/mspm0_recover.sh` then holds and halts the core with nothing written. Unplugging and cutting the hub port's power do not help: the board keeps its power, and an SRAM marker survived a 10 s hub-port cut. Never stop a script while it writes flash. Do not run `frl identify` on the looping chip in between with an older frl (its C2000 read puts the port back to -615; the current one stops after SWD answers). Evidence: `mspm0g5187/bench/logs/recovery-2026-12-08/README.md`.

## Mistakes to avoid

- Do not call SysConfig's generated `SYSCFG_DL_GPIO_init` a second time after setting the sensor power pins. The generated function writes every pin's initial value, so it switches the sensors off again (one Sensors BoosterPack run read `none` for everything). Set power pins after the last init call.
- Do not reset the chip from the debugger while an NPU inference is in progress; it leaves the NPU stuck for the next run. Flash with DSLite and let the image run; halt and read without a reset.
- Do not write the alarm listener's learned record to the data flash as two 64-bit writes; the second one fails. One write per record.

## CherryUSB and OpenBLT

### The CherryUSB host script cannot load libhidapi on an Apple-silicon Mac

Run `brew install hidapi`; the Intel copy under `/usr/local/lib` is an x86_64 file and `dlopen` refuses it. Evidence: `ports/cherryusb-mspm0/logs/libhidapi-load-error.txt`.

### The CherryUSB echo fit gave 544.4 kB/s once and 559.5 kB/s twice

Not explained; a host-side stall is suspected and was not checked. Evidence: `ports/cherryusb-mspm0/logs/throughput-fit.txt`, `ports/cherryusb-mspm0/logs/throughput-fit-repeat.txt`.

### With 512-byte USB transfers the tail of a send may stay unread

A host that sends a multiple of 64 but not of 512 bytes with no short packet may leave the tail unread; not tested, no log. The suspect is the stack's receive handling; it was not checked. The 64-byte default does not have that limit.

### BootCommander does not connect to the OpenBLT bootloader after a reset

Start it right after `xds110reset` and pass `-t6=400`; only 115,200 baud was run. Evidence: `ports/openblt-mspm0/README.md`.

## UF2 bootloader

The bootloader is in `ports/uf2-boot-g5187/` ([README](../ports/uf2-boot-g5187/README.md)).

### Can I load a program by copying a file to a drive?

Yes, with `cp` in a terminal: `cp app.uf2 /Volumes/G5187BOOT/` programs the application at 53 kB/s and the board starts it, 12 of 12 copies, with a 15.9 kB bootloader. Finder, Windows and Linux were not tried. Evidence: `ports/uf2-boot-g5187/logs/proof-big-run.txt`.

## MLPerf Tiny runner, TFLM images

### `LINK FAILED kws cmsis`: why does the MLPerf Tiny keyword model not link with CMSIS-NN on the MSPM0G5187?

The image is at least 10.1 kB over the 128 kB of flash at `-Os` and 4.4 kB at `-Oz`. Build the reference kernels. Log: `ports/mlperf-tiny-ti/logs/link-g5187-kws-cmsis.txt`.

### Does the NPU keyword model clear 90 percent on the official MLPerf Tiny clips?

No: 897 of 1,000 on the Mac, 3 short. Log: `ports/mlperf-tiny-ti/logs/host-npu-models-kws01.txt`.

### `WARNING: Failed to get name.` appears once at the start of the MLPerf Tiny runner. Is something wrong?

No. The runner reads the end of the start-up text as the first reply, retries and carries on; seen on the Mac build (`ports/mlperf-tiny-ti/logs/host-name-retry.txt`).

### The MLPerf Tiny runner prints `ERROR 2 - loop exited before 10 seconds elapsed.` or `No response to command infer`. What now?

The five windows together last under 10 s, or one lasts over 30 s; raise or lower `--infer`. Source: `third-party/mlperf-tiny/runner/`.

### The start-up text holds `e-[AllocateTensors failed, arena N]`. What now?

The arena is too small for the model on this core; pass a larger one in bytes as the last argument of `build.sh`. Source: `ports/mlperf-tiny-ti/src/th_tflm.cc`.

## QMK keyboard firmware

### Does the QMK image type its test string into my window on the LP-MSPM0G5187?

No. The keyboard interface announces vendor usage page 0xFF00, so the host does not treat it as a typing keyboard; the check reads its reports through hidapi. Log: `ports/qmk-mspm0/logs/transient-proof-run1.txt`.

### Why has the wear-leveling QMK image not run on the LP-MSPM0G5187?

The first flash of the ELF stopped because the loader refuses a length that is not a multiple of 8, and runs 2 and 3 found no USB device in 25 s. The probe then gave connect errors, and the padded image was not tried. Logs: `ports/qmk-mspm0/logs/wl-proof-run1.txt` to `wl-proof-run3.txt`, `ports/qmk-mspm0/logs/restore-after-wl-attempt.txt`.

## ChibiOS

### ChibiOS stops the build with `CH_CFG_USE_TM requires PORT_SUPPORTS_RT` on the MSPM0G5187

The Cortex-M0+ has no cycle counter, so the kernel's time-measurement module cannot run. Set `CH_CFG_USE_TM` to FALSE in `chconf.h`; the suite then runs 48 cases (`ports/chibios-mspm0/board/chconf.h`, `third-party/chibios/os/rt/include/chtm.h` line 52; 3 runs in `ports/chibios-mspm0/logs/rt1.txt` to `rt3.txt`).

### Pin driver code that adds 32 per port module to a pad number reaches the wrong IOMUX register

PA10 is PINCM21. The pad-to-register numbers are irregular. Build a table from the SDK device header, as `ports/chibios-mspm0/host/gen_pincm.py` does; the 36 of 36 pin checks pass with it (`ports/chibios-mspm0/logs/hal1.txt` to `hal3.txt`).

### A USB device driver that waits for a status-stage packet after an IN request never sees one

The MUSB core finishes that stage itself once DATAEND is set with the last packet, so the driver reports it from the interrupt. See `ports/chibios-mspm0/chibios-port/os/hal/ports/TI/MSPM0/hal_usb_lld.c`, `e0_status_out_pending`; the CDC echo then matches in 15 of 15 blocks (`ports/chibios-mspm0/logs/usb-proof-run1.txt` to `run3.txt`).

### A log-structured flash write loses every second word

A flash program command issued right after another one is dropped while reporting success. A page of valid records with erased words between them (debug read) is this. Wait until the flash controller reports no command in progress between commands: 12 of 12 words present afterwards (`ports/chibios-mspm0/logs/eeprom-flash-probe-before.txt`, `ports/chibios-mspm0/logs/eeprom-flash-probe.txt`, 2026-12-14).

### Does a flash write cut short by a reset leave a bad word or a hang?

 A flash write left half done by a reset: 120 resets sent inside write bursts left no unreadable word and no hang. A forced wrong ECC byte (0xFF or 0x00 through the manual-ECC program call) read back cleanly with no NMI, so an uncorrectable flash word has not been made on this chip (`ports/chibios-mspm0/logs/eeprom-inject-run2.txt`).

### A backup read stalls with the probe attached and the board running

 After one stalled read OpenOCD could not attach until `tools/recovery/mspm0_reconnect.sh` ran once (`ports/chibios-mspm0/logs/eeprom-backup-restore.txt`, `ports/chibios-mspm0/logs/reconnect-g5187-1.txt`, 2026-12-14).

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-31. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- A retargeted example whose linker file is the G3519 map puts the stack top outside RAM; the chip faults in a reset loop (DSLite: Connection to MSPM0 core failed) (`mspm0g5187/FAQ.md`, 2026-10-24)
- A flash write stopped mid-way (run script stopped while frl flash wrote ll_adc_sw, 2026-12-08 about 14:30): main flash held the new image to 0x3BCF, 0x3BD0 to 0x47FF erased (the reset handler at 0x435A and fault handlers at 0x4368 and 0x4374), the old image's tail at 0x4800 to 0x9FFF. The core locks up at boot and the chip resets in a loop (RSTCAUSE 0x15 CPULOCK, BOOTDIAG 0x07, DPREC0 alternating 0x00600003 and 0x00620003). NONMAIN untouched. frl identify then reported FRL-E010 'no answer on SWD or JTAG', and its C2000 DSLite fallback left the debug port refusing OpenOCD's xds110 connect (command 0x0f error -615) until a TI DSLite or CCStudio connect ran; identify now stops after SWD answers and reports FRL-E008. Never stop a script while it writes flash (`mspm0g5187/bench/logs/recovery-2026-12-08/README.md`, 2026-12-08)
- A Class B self-test image put the chip in a 36 ms watchdog reset loop: a watchdog reset clears SRAM, so the image restarted itself forever; recovered without an erase (`mspm0g5187/FAQ.md`, `mspm0g5187/AGENTS.md`, 2026-12-08)
- A software reset sent over the debug link (0x05FA0004 written to 0xE000ED0C, SYSRESETREQ) while the application ran left the core stopped in a fault, program counter 0x1712 in the bootloader's default handler, in 4 of 4 hunts within 22 rounds; cause suspected, not confirmed. The reset line restarts it (xds110reset, 40 of 40) (`ports/uart-update-mspm0/logs/reset-hunt-sysresetreq-1.txt`, `ports/uart-update-mspm0/logs/reset-hunt-xds110.txt`, 2026-12-14)
- An EEPROM power-loss test image hung at every boot and read flash at once, so a debugger could not halt it; frl restore failed with FRL-E006 (OpenOCD could not halt the core). No torn flash word was involved: 120 later resets during writes found none. The image had two faults: flash program commands sent back to back dropped every second word, and the kernel's default use of NMI meant an NMI never returned (`mspm0g5187/bench/logs/recovery-2026-12-14/reconnect.txt`, 2026-12-14)
- The signed update bootloader's application stopped after its first confirm, and at every start after that: the confirm log sector held programmed 0xFF from a restored backup, so the first write there left an uncorrectable ECC error, and reading it raised an NMI (NMI status 0x10, failing address 0x3008). Erase a log sector before its first use (`ports/uart-update-mspm0/logs/signed/nmi/registers.txt`, 2026-12-19)
- Regression bench, 2026-12-22: its RAM-fill image had a 92 byte load block, not a multiple of the 8 byte flash word. DSLite erased main flash, refused the block ('it should be divisible by 8') and failed its own verification (read 0xFF at 0x0). With main flash blank the chip sat in a reset loop: every later DSLite connect said 'Connection to MSPM0 core failed', the flash of the backup included. Data flash was not written. The bench now refuses such an image before any flash (`docs/research/regression-bench-2026-12-22.md`, 2026-12-22)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| sweep/results-g3519-port/tools/recover.sh with recover_halt_g5187.tcl (wait-for-debug hold), then program the backup (twice; main and data flash read back equal to the backup) | remote | proven | `mspm0g5187/sweep/results-g3519-port/tools/recover.sh`, `mspm0g5187/FAQ.md`, 2026-10-24 |
| One TI DSLite connect to wake the debug port (its core connect fails, which is expected), then the non-erasing ladder with no backup folder (wait-for-debug hold, halt at the reset vector, nothing written): tools/recovery/mspm0_reconnect.sh mspm0g5187 <serial> (OpenOCD went from -615 to DPIDR 0x6BA02477 after the DSLite connect on 3 of 3 tries; the core halted at PC 0x435A (DHCSR 0x03030003, DFSR 0x8) and frl identify then passed 3 of 3. The chip stays halted, not repaired: write the backup's main flash next (mspm0_recover.sh with the backup folder, or frl restore). frl identify now stops after SWD answers (FRL-E008), because its old fallback chain (a C2000 DSLite read) put the debug port back to -615) | remote | proven | `mspm0g5187/bench/logs/recovery-2026-12-08/README.md`, `tools/recovery/mspm0_reconnect.sh`, `tools/recovery/mspm0_recover.sh`, 2026-12-08 |
| CCStudio scripting (ccs/scripting/run.sh) with settings.set('EnableWaitForDebug', true) on CORTEX_M0P before target.connect(), then halt and read (2 of 2: core halted at its reset vector, main flash and NONMAIN read back with memory.saveData; reports Error -1266 'held in reset' once and then connects. Disconnect lets the core run back into the loop) | remote | proven | `mspm0g5187/bench/logs/recovery-2026-12-08/README.md`, `mspm0g5187/bench/logs/recovery-2026-12-08/wfd_probe_g5187.js`, `mspm33c321a/tools/recover_probe.js`, 2026-12-08 |
| tools/recovery/mspm0_reconnect.sh (non-erasing wait-for-debug ladder), then write the saved image (no erase of the chip was needed) | remote | proven | `tools/recovery/mspm0_reconnect.sh`, `mspm0g5187/FAQ.md`, 2026-12-08 |
| tools/recovery/mspm0_reconnect.sh mspm0g5187 <serial> <backup folder> (one DSLite connect, the non-erasing wait-for-debug ladder, then the saved main flash written and read back) (for the EEPROM test image that hung at boot: main flash read back equal to the backup (128 kB) and the board ran again. The write's CRC step timed out once and the byte compare after it passed. NONMAIN untouched, no mass erase) | remote | proven | `mspm0g5187/bench/logs/recovery-2026-12-14/reconnect.txt`, 2026-12-14 |
| Write the bootloader again with the log sector in the erase range: BL_LAST=0x37FF bash flash.sh out-signed/bl.out <serial> (ports/uart-update-mspm0) (for the ECC error in the confirm log; three proof runs passed afterwards. NONMAIN untouched, no mass erase) | remote | proven | `ports/uart-update-mspm0/logs/signed/flash-bl.txt`, `ports/uart-update-mspm0/logs/signed/run1.txt`, 2026-12-19 |
| tools/recovery/mspm0_reconnect.sh mspm0g5187 <serial> <backup folder>, once the hub had been quiet for 10 minutes (main flash read back equal to the backup (128 kB). The DSLite connect answered Error -261 and the ladder still worked; the write's CRC step timed out once and the byte compare after it passed. NONMAIN untouched, no mass erase) | remote | proven | `mspm0g5187/bench/logs/recovery-2026-12-19/restore.txt`, 2026-12-19 |
| tools/recovery/mspm0_reconnect.sh mspm0g5187 <serial> <backup folder> after the RAM-fill image erasure (once. Data flash (8 kB at 0x41D00000) read back equal to the backup (sha256 starts 7d2c7ac4888b). Main flash (128 kB) reads equal to the backup too: the bench's backups of 2026-12-22 before the erasure and of 2026-12-23 hold the same main flash (sha256 starts f4bee8e0ca76)) | remote | proven | `docs/research/regression-bench-2026-12-22.md`, `docs/research/bench-postmortem-2026-12-23.md`, 2026-12-22 |
| Unplug the board's own USB cable (leave the debug cable in) when the USB hub it shares with its probe keeps resetting itself (one observation: 384 hub resets in the 10 minutes before, 0 in the 10 minutes after the cable came out. The timing fits that cable as the cause; it was not plugged back in to check) | hands | proven | `mspm0g5187/bench/logs/recovery-2026-12-19/restore.txt`, 2026-12-19 |

Do not: uhubctl power-off of the probe's hub port (1-1.4 port 3), 10 s (the probe left USB within 1 s and was back 0.5 s after on, but an SRAM marker at 0x20201000 survived and the halted core stayed halted: the board keeps power; `mspm0g5187/bench/logs/recovery-2026-12-08/README.md`, 2026-12-08).

<details>
<summary>Also tried, did not work (3)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| xds110reset -s <serial> -a assert, about 2 s, then -a deassert (POR-class nRST hold), with an OpenOCD connect while held and right after (OpenOCD still got -615 while held and 0.3 s after release; DSLite reached the debug port 30 s later, so the hold may have helped, not shown) | remote | failed | `mspm0g5187/bench/logs/recovery-2026-12-08/README.md`, 2026-12-08 |
| frl restore after a reset pulse tore a flash word (FRL-E006: OpenOCD could not halt the core while it sat in the NMI; run mspm0_reconnect.sh instead) | remote | failed | `mspm0g5187/bench/logs/recovery-2026-12-14/reconnect.txt`, 2026-12-14 |
| frl restore while the board's USB hub is resetting itself (2 of 2 tries failed (FRL-E006, FRL-E099); the hub dropped the probe about every 1.4 s. Wait until the hub is quiet, then write) | remote | failed | `docs/next-session.md`, 2026-12-19 |

</details>

USB hub ports recorded for this board:

- The probe's hub port does not cut power, 2026-12-08. SRAM marker test 2026-12-08: a word written at 0x20201000 through the debug port survived a 10 s `uhubctl -l 1-1.4 -p 3 -a off` (USB3 twin 1-2.4 port 3 off with it, empty), and the halted core stayed halted; the probe left USB within 1 s and was back 0.5 s after on.
- The hub port that feeds the probe's sub-hub power cut not checked, 2026-12-14. The sub-hub behind this port (1-1.4 with 1-1.4.4: G5187, MSPM33, L2228, L1306, C1104) dropped off the Mac during port runs; `uhubctl -l 1-1 -p 4 -a cycle -d 5` brought all five probes back within about 30 s, no hands.

Restore: OpenOCD prog.sh: program backup-flash.bin 0x0 verify. Regions: main and data flash. (`mspm0g5187/FAQ.md`)

<!-- recovery:end -->
