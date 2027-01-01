# TI LP-AM13E230 LaunchPad development kit: errors, causes and fixes

Errors and fixes from the AM13E2x SDK 26.01.00.03.STS on an Intel Mac, checked on the board, with TI's public user guide SLVUDH9. Each answer starts with the fix. 1 kB = 1,024 bytes.

**What caused it**, one tag per answer: Our mistake, Setup or handling, TI example default, Tool or docs, Chip limit, Third-party behavior, Unknown.

## Building and connecting

### DSLite fails with error -1141 on the LP-AM13E230. What does it mean?

No fix for -1141 itself is recorded, and what the number means is not known. For the lockout it was seen with, hold S5 (BSL invoke), tap S1 (nRST), release S5, then flash the restore image: the board's recovery table records this as proven and cites no log for it. The recovery is dated 2026-10-24 in the methods table under "When the board stops answering" on this page. Seen once here, on 2026-10-21, from DSLite, while the chip held a test image that sleeps in STANDBY0 and never wakes; four hours later the same connect failed with error -613 (rows `audio_algo_cycles`, status waiting, in `data/results/am13e230.csv`).

### The SDK's make command cannot find CCStudio or SysConfig on a Mac. What do you pass?

Pass the real paths, or build the way `am13e230/prebuild.sh` does. The SDK's `make/host_os.mk` treats macOS (Darwin) as Linux, and `imports_am13e230x.mk` then looks for CCStudio in `~/ti/ccs2100/ccs` and SysConfig in `~/ti/sysconfig_1.28.0`. TI's Mac installers put them in `/Applications/ti`. The SDK also builds through CMake and Ninja, and CMake is not part of CCStudio. On this Mac: `CCS_PATH=/Applications/ti/ccs2101/ccs`, `SYSCFG_PATH=/Applications/ti/sysconfig_1.28.0`, and SysConfig's own Node.js at `/Applications/ti/sysconfig_1.28.0/nodejs/node`. Written from the SDK files, not seen on a board.

### A new LP-AM13E230 shows no blinking LED and prints nothing. Is it broken?

No. Load a program and it will run. The board ships with empty flash, so only the power LEDs light until you load something. On a revision E2 board (MCU178E2 on the back) all 512 kB of main flash read twice as 0xFF in every byte. The 8 kB NONMAIN area held data, which was saved. The serial port stayed silent for 5 seconds after power-up, as expected with no program. The debug probe works the whole time, so flash an SDK example over USB and the LED blinks. Checked 2026-10-08 with AM13E2x SDK 26.01.00.03.STS and probe firmware 3.0.0.41.

### Every read of an LP-AM13E230 fails with error -614 (or -615). What do you do?

Unplug the USB cable, plug it back in, and read again. After a debug connection in CCStudio where `restart` was sent while the target was still running, the debug port stops answering until the board is power-cycled over USB. To avoid it, read the target state after loading, `pause` if it says Running, and only then `restart` and `continue`. The program already sits in flash, so the board runs it after the replug. Seen 2026-10-08 with CCStudio 21.0.1 and probe firmware 3.0.0.41. A second cause, found 2026-10-10: a connection file you write or copy yourself can fail with -615 on every try, even after a replug, while `am13e230/AM13E23019_<probe serial>.ccxml` works. Setting the property `SWD.SWJ_DP_DEFAULT_MODE` to 0 in your own file clears it. Use this repo's file (change the serial) or set that property. A third case, seen 2026-11-18: after the Zephyr `hello_world` image of 2026-11-13 ran, neither a replug nor nRST helped, but TI's OpenOCD at 100 kHz still attached (`am13e230/tools/attach_slow.sh`); the saved image was written back with `flash write_image erase` and DSLite connected again. That write erases main flash, so back the board up first. Why the image blocks SWD is not traced (`am13e230/data/logs/recovery/2026-11-18-swd-615.md`, [Zephyr driver page](../portability/zephyr-drivers/m33/README.md)).

### `xds110reset` reports no error but the LP-AM13E230 does not restart. Why?

The probe's reset line is not connected to the chip's reset pin on this board revision. TI confirms it on its E2E forum (thread 1703670) and plans the fix for board revision B; until then, a jumper wire from J12's reset pin to J2 pin 16 connects it. On the lab's board the console counter ran straight through `xds110reset -a toggle` (`ports/nanomodbus-am13/logs/probe-reset-test.txt`, 2026-12-13); the jumper has not been fitted here. Restart the program with the S1 button, a software reset or a USB replug.

### A program that sleeps in STANDBY never wakes on the LP-AM13E230, and reset does nothing. Is the board dead?

No. Hold S5, tap S1, and flash a program that does not sleep. TI's errata sheet for the chip (SLAZ778A) lists it as LFOSC_ERR_01, for silicon revision 0: the low-frequency oscillator does not start in STANDBY, so a watchdog cannot wake the chip, a debugger cannot connect and the reset pin cannot reset it. The same sheet's RST_ERR_01 (revisions 0 and A) says a reset pulse shorter than 1 ms can hang the chip until power is cycled. The lab hit the first on 2026-10-21 (`ports/msp430-to-mspm0/lpm3-wake/PORT.md`). Which revision the lab's chip is has not been read: TI says the DEVICEID field is not programmed on these parts (E2E thread 1698153), so the package marking is the only source.

### A DSLite write verifies, then the console is silent. The same image runs when I flash it by hand. Why?

The write sent no reset, so the new image ran on the old program's cached flash lines and hit a HardFault in start-up. Add `-r 1` to the DSLite command. Seen on an LP-AM13E230 on 2026-12-31 with `-f -v -u`: the flash cache register (0x4002900C) still read 6, the CPU used the old vector table, and the fault status register `CFSR` read 0x01000000 (unaligned access). Verify passed because the debugger reads flash past the cache. It depends on what ran before: with the same program already on the board, the write worked. From another program the console stayed silent 4 of 4 times, then 3 of 3 more. With `-r 1` it answered 3 of 3, and with the caches switched off over SWD first it also answered 3 of 3. `-r 1` has one recorded `Error -614` lockup on this board, cause unknown. In this repo's bench runner, `"reset": 1` in `boards.json` adds `-r 1` (`am13e230/bench/reset-on-write-2026-12-31/how.md`).

## Running and measuring

### `frl identify` answers, but OpenOCD says "Examination failed" (FRL-E006) and the chip seems to reset over and over. What do you do?

Run `bash tools/recovery/am13_vtor_fix.sh <probe serial> <log folder>`. Under a wait-for-debug hold, read GSC VTOR_NS at 0x40047B84: 0x20000000 there sends every reset to empty SRAM (stack pointer 0, program counter 0), and the core locks up and resets again. The script writes 0 to that register and resets the chip through the debug port; nothing is written to flash and nothing is erased. The chip then boots on its own and a plain attach works. A system reset, a boot reset, a software power-on reset and a hub-port power-off do not clear it; a USB unplug does. Never stop a script while it writes flash. Evidence: `am13e230/bench/logs/recovery-2026-12-08/README.md`.

### TI's CoreMark example for the LP-AM13E230 prints nothing and the score is not shown. Where is it?

Send `printf` to a RAM buffer and read the buffer with the debugger. The example's `ee_printf` is the C library `printf`, which writes only through the debugger's console, and its timing variables are file-local. A 15-line `ee_printf` replacement that appends to a RAM buffer keeps TI's other files unchanged. TI's example also sets 1k iterations, a run of 1.15 s; the script raises it to 9,000 so a run lasts about 10 s, as CoreMark requires. Result on this board: 871.6 per second at -O3 (data sheet: 870). Checked 2026-10-08. The build uses `-fno-builtin-printf` so that CoreMark's closing "Correct operation validated" line (a plain `printf("...\n")` the compiler would turn into `puts`, which skips the buffer) reaches the buffer; read 2 kB (`cm_log:2048`).

### Which header pins carry the outputs of the motor PWM unit MCPWM4?

All six are on BoosterPack header J4: 1A on pin 40 (PB3), 1B on pin 39 (PA7), 2A on pin 38 (PB1), 2B on pin 37 (PA2), 3A on pin 36 (PB2) and 3B on pin 35 (PA25). Source: the user guide SLVUDH9 Figure 2-9 (BoosterPack header pinout), and the SDK's `examples/driverlib/mcpwm/mcpwm_basic_pwm_generation/README_AM13E230X.md` lists the same pins. The stepper and L293D demos use the three A outputs. The user guide's Table 3-2 shows 1B, 2A and 3B routed differently on a revision E1 board. Checked 2026-10-10 against three sources, not with a scope.

### A program does not start after DSLite flashes it, or stops when memory is read. What do you do?

Flash with a system reset and run, and read once after the program should be finished. `DSLite flash -c <ccxml> -e -f -v -r 1 -u -t 60 <image.out>` started the program every time on 2026-10-08. A DSLite memory read connects with halt-on-connect, and on this board it sometimes left the core halted, so a loop that polls a result word can end the run. `am13e230/tools/run_image.py` flashes this way, waits, then reads once. Do not stop a DSLite process that you did not start: a killed one can hold the probe and the next call fails with error -260 until it is gone.

### The CoreMark score drops 30 percent at -O2 against -O3. Is something wrong?

No. On the AM13E230 with TI Arm Clang 5.1.1.LTS the same files give 872.4 at -O3, 612.7 at -O2, 477.1 at -Os and 438.1 at -Oz, and TI's own port gives the same four figures within 0.1 percent, so it is the compiler and not the port. Quote the flag with the score.

### Can you spin a motor from this board without a motor BoosterPack?

Yes. The Freenove kit's 28BYJ-48 stepper on its ULN2003 board runs from four output pins (J4 pins 40, 38, 36, 34), 5 V from J3 pin 21 and GND from pin 22: `am13e230/stepper-uln2003/`, `./build.sh --flash`. The kit's DC motor through its L293D chip in the breadboard uses two MCPWM outputs instead (`am13e230/motor-l293d/`, program built, not run on a motor). TI's own motor examples all need a BOOSTXL-DRV8323RH or DRV8329A BoosterPack and a three-phase motor. If the stepper buzzes without turning, two of the four signal wires are swapped.

### The SDK's mathlib/fastrts example stops with a usage fault (CFSR 0x80000). What do you do?

Add a `_system_pre_init` function that turns the TMU on, or build the example at -O0. CFSR 0x80000 means an instruction for a coprocessor that is off. The SDK sets the TMU access bits in `Device_Init()`, but the compiler treats the TMU intrinsics as pure and, when their inputs are constants as in this example, moves them to the top of `main()`, before `Device_Init()`. The faulting address, read on 2026-10-10, was inside `main()` with CPACR still at 0x00F00000 (FPU on, TMU off). Putting `SCB->CPACR |= 3` as the first line of `main()` does not help, because the compiler moves the instructions above it as well. This works at -O2:

```c
int _system_pre_init(void)   /* the C startup calls this before main() */
{
    SCB->CPACR |= (3UL << 0);  /* CDE coprocessor 0, the TMU */
    __DSB(); __ISB();
    return 1;
}
```

With it the example runs with CFSR and HFSR at zero. The same fix applies to any program that calls the TMU before `Device_Init()` returns. Checked with AM13E2x SDK 26.01.00.03.STS and TI Arm Clang 5.1.1.LTS.

### A flash write passes verify but the old program still runs, or the new one never starts. What do you do?

Clear the flash caches while the core is halted, then write and reset. A program that switched the flash caches on (TI's examples do at 160 MHz) leaves old flash lines in them. The debugger reads flash past the caches, so verify passes, and the reset then fetches the old vector table from the cache. Clear `FRI FRD_INTF_CTRL` (0x4002900C: bit 1 data cache, bit 2 code cache) before the write. The LED toggles at the new image's rate after the reset. Seen 2026-10-22 on the AM13 and MSPM33 chips: the PC sat inside the previous image after a correct write.

### `Failed: Target is not halted` appears at the end of a DSLite flash. Did the flash fail?

No: the line comes after `Program verification successful`, so the image is written and verified, and the next step is to check that it runs with a pin read or 10 ms sampling of PA5 (LED4). DSLite tries one more step after the program has already started running. Check with a pin read or 10 ms sampling of PA5 (LED4).

### The NNC build for the neural accelerator prints `GCONV layer NOT offloaded to TI-NPU`, or the `type=m33cde` build faults with `CFSR 0x100`. What do you do?

Use the NPU build or plain C. The GCONV message means that layer runs on the CPU, so the 30k occupancy model gains only 2.4 times instead of 4.7 to 8.8; expect it. The `type=m33cde` build (custom instructions on the CPU) does not compile cleanly with TI Arm Clang 5.1.1: NNC 2.1.2's generated code gives an incompatible-pointer-types error in `lib2.c`, and with that error turned into a warning the program takes an instruction bus error (`CFSR 0x100`, `HFSR` forced) before the first result. The cause was not chased.

### Does a float32 ONNX model run on the LP-AM13E230 without quantization?

Yes. Convert it with `tools/byom` and build the C it writes. TI's NNC guide covers models quantized with TI's own scheme, so a float model has no vendor path, but the Cortex-M33 has a single-precision FPU and plain float32 C runs as is. Float32 CNNs from torch, a scikit-learn tree and forest, and an XGBoost model each gave the training tool's class on 20 of 20 vectors, in 0.392 to 22.48 ms at 200 MHz for the four CNNs, 0.8 to 1.2 times the int8 plain-C time. Rows `byom_latency` and `byom_agreement` in `data/results/am13e230.csv`; the method is in [the float-versus-int8 page](../docs/experiments/2026-10-30-am13e230-byom-float-vs-int8.md). The one exception is ResNet-8, which does not fit in float.

### Why does an ONNX Runtime int8 model put 0 layers on the TI NPU?

Quantize with TI's `tinyml_torchmodelopt` (post-training or quantization-aware) instead. NNC accepts the `ti-npu` target for an ONNX Runtime QDQ int8 model and compiles it, but its offload report lists every operator as not offloaded (the report text is paraphrased in the rows, not quoted): it considered only the max-pool and refused it for NCHW layout and input padding. The model then runs in NNC's generic C on the CPU, at 0.95 to 1.65 times the float model's time. The NPU matcher takes only the graph form TI's exporter writes (Mul, Floor and Clip requantization). TI's post-training option reached the NPU with no retraining at a cost of 0 to 9.7 points of test accuracy. Rows `ai_occ_latency`, variants `occ_float_*-ort-int8-nnc`, in `data/results/am13e230.csv`.

### Why does float ResNet-8 not fit on the LP-AM13E230?

It needs more RAM than the chip has; use the int8 build. The float32 model needs 304 kB of weights and 224 kB of working RAM, and the link needs 297 kB of RAM (.bss 0x4a418) against 96 kB. The int8 build needs 56 kB and ran in 201.6 ms with CMSIS-NN. NNC's CPU-only build of the TI-quantized ResNet-8 does not fit either (106.1 kB workspace against 96 kB of data RAM); its NPU build fits at 85.7 kB. Rows `resnet8-float-c-o3` (status does_not_fit) and `resnet8-ti-qat-nnc-cpu` in `data/results/am13e230.csv`.

### Why does TI's QAT convert step give class 5 for every ResNet-8 image?

Use the standard PyTorch block (padding 1 on every 3x3 conv, no pad modules) and fine-tune the float model first. With the explicit pad modules that copy TF's bottom-and-right "same" padding, torch's FX lowering first refused the graph; after moving the ReLU after the pad, `TINPUTinyMLQATFxModule` converted a model that scored 10 percent although the fake-quantized model scored 88.6. The standard block converts correctly but shifts the stride-2 convs by one pixel against MLPerf's weights (float falls to 60.2 percent), so 6 epochs of fine-tuning restored 87.2 percent. The cause inside the convert step was not traced. See [the float-versus-int8 page](../docs/experiments/2026-10-30-am13e230-byom-float-vs-int8.md).

### A program on the LP-AM13E230 stops and you do not know where. How do you find the line without a debugger?

Add the crash-dump kit, `ports/crashdump-mspm0/` (CORTEX-M33.md). It saves the fault in RAM the start-up code does not clear, resets, and prints one `CD1:` line that a script on your Mac turns into the function, the line and the reason. Here it named 36 of 36 deliberate faults of 12 kinds in 3 runs (`ports/crashdump-mspm0/logs/m33/board-am13e230-O1.txt`). To have a stack overflow caught and named, set the stack limit at the start of `main`; the page has the two lines of C and the linker line.

## Zephyr

### After flashing a Zephyr `hello_world` built with PR 110526 on the LP-AM13E230, the console is silent and DSLite says `Error -615`. How do you get the board back?

Attach with TI's OpenOCD at 100 kHz (`am13e230/tools/attach_slow.sh`), read main flash, then write the saved image back with `flash write_image erase`; DSLite connects again afterwards. The write erases main flash, so have a backup first. The image built with the MSPM33 UART pull request (PR 110526) printed nothing on 2026-11-13, and by 2026-11-18 the board no longer answered DSLite (no SWD header); why was not traced. Record: 2026-11-18-swd-615.md. Page: [portability/zephyr-drivers/m33](../portability/zephyr-drivers/m33/README.md).

### `west build -b lp_am13e230 samples/basic/blinky` stops with `'__device_dts_ord_DT_N_ALIAS_led0_P_gpios_IDX_0_PH_ORD' undeclared here`. What is missing?

Zephyr's board for this LaunchPad kit has no LED, GPIO or serial driver, so there is no `led0` for blinky to use. Use `am13e230/zephyr/led-proof`, which writes the GPIO registers directly, or TI's own SDK example. Seen on Zephyr `main` (commit `11808e9ea`, 2026-10-10). `hello_world` builds for the board but prints nowhere, because the board file chooses no console. The 4.4.2 release has no `lp_am13e230` board at all.

### `west flash` for the LP-AM13E230 says the OpenOCD cannot find the chip or a flash driver. What do you use?

Build upstream OpenOCD from source: the OpenOCD in Zephyr's SDK and the xPack builds have no AM13E230 flash driver. On macOS run `brew install autoconf automake` first, then the steps in `am13e230/zephyr/README.md` (3.5 minutes). Built 2026-10-10 on an Intel Mac; flashing with it was not run.

## Restore

### `frl restore` for the LP-AM13E230 stops with `unexpected manufacturer ID in DID=0x00000000`, or with `Timeout waiting for flash command completion` and `failed erasing sectors 0 to 255`. What do you do?

Update to the current `frl` and run `frl restore` again: it repeats the OpenOCD write up to 2 more times on those two messages, then writes the saved image with DSLite and checks the read-back before the board runs. On 2026-12-13, 2 of the first 3 restores of one backup stopped with these two messages in turn (`tools/frl/logs/2026-12-13-faults/am13-restore-cycle-1.txt`, `am13-restore-cycle-2.txt`); the next 4, with the change, all read back equal, one of them after a third OpenOCD try (`am13-restore-cycle-5.txt`). A DSLite write forced past the OpenOCD tries read back equal as well (`am13-forced-dslite-fallback.txt`). On an older `frl`, write the saved image by hand: make a hex file from `main-flash.bin` (base address 0) and run `DSLite flash -c am13e230/AM13E23019_<serial>.ccxml -e -f -v <hex>` (no `-r` or `-u`, so the board does not start), then compare the flash read back with the backup's sha256 before the board runs. A failed OpenOCD erase can leave main flash partly erased, so do not start the board before the read-back matches. Seen on 2026-12-05 with a one-bank image and with a two-bank image alike: after `reset halt` the first read of the device ID (0x60111004, `FACTORYREGION.DEVICEID`) returns 0 in about one session in three. Waiting after `reset halt` does not help, and one extra read of 0x60111004 before `flash probe 0` is not a fix (`ports/mlperf-tiny-tflm/README.md`). The cause of the zero read is not traced. Test: `tools/tests/test_frl_restore_transient.py`.

## Peripherals checked with no wiring

### How do you test the LP-AM13E230's ADC, a pin interrupt, SPI and a PWM output when nobody can wire anything?

Use what the chip does to itself. ADC: drive PA16 as a GPIO output and convert ADC0 input 15; high reads 4095 and low reads 0 to 4. Pin interrupt: write the pin to the GPIO interrupt-set register for a software interrupt, or drive the pad as an output with its input on for real edges. SPI: DriverLib's `DL_SPI_enableLoopbackMode` joins the output to the input (SPI on UC0, 0 mismatches for 64 bytes). PWM: MCPWM4 output 1A is PB3 (J4 pin 40); switch its pad's input on and read GPIO1 DIN31_0 (0x400F3380) with the debugger: a 50.0 ms period with 25 and 75 percent duty read back. The timers need no check pin: compare against TIMG12, which counts 100 MHz at a 200 MHz CPU. Logs: `am13e230/bench/logs/st-2026-12-08/`, 3 runs each.

### Does the LP-AM13E230 run at 250 MHz?

Yes. SysConfig `sysctl.SYSPLL_Qdiv = 40` with the 25 MHz crystal of a Rev E2 board gives CPUCLK 250 MHz and the timers 125 MHz; with SDK 26.01.00.03 the start-up code needed no change and `HAL_Delay(1000)` measured 1000.0008 ms against a timer in 3 of 3 logs. `Qdiv = 32` is 200 MHz. Log: `am13e230/bench/logs/st-2026-12-08/t_delay-250mhz-run1.txt`.

### Is the crystal on the LP-AM13E230 25 MHz or 20 MHz?

25 MHz on a Rev E2 board (MCU178E2 printed on the back). TI's Rev A schematic (SLVMFF5, revision history) changes it to 20 MHz. Read the revision on your board, then set SysConfig's SYSCTL, HFCLK, "External HF Clock Frequency (Hz)" to match: 25000000 (the default) or 20000000 (`sysctl.HFCLK_Freq_input` in the `.syscfg`), and check that the CPU frequency SysConfig shows is the one you want. By arithmetic, not run: a program that takes its clock from the crystal and was built for the wrong one is off in every delay and baud rate derived from it. 25 MHz settings on a 20 MHz crystal run 20% slow. 20 MHz settings on a 25 MHz crystal run 25% fast if they run at all, since the PLL is then asked for more than you set. The E2 value is measured (2026-12-29): with the CPU clocked straight from the crystal, the cycle counter read 25.0003, 25.0006 and 25.0006 MHz against the computer's clock over 30 s. No Rev A board was checked. Logs: `am13e230/bench/hfxt/hfxt.log` and, with the CPU on the internal oscillator as a control, `hfxtctl.log`.

### `frl flash` stopped with `Timeout waiting for flash command completion` on the first try. What now?

Run it once more and wait for it, and never stop the command while it writes. The second call wrote and read back the image, and the chip booted (2026-12-08). Seen once.

## I2C and DMA on the LP-AM13E230

### Can the LP-AM13E230's I2C controller talk to its own target with no wire?

No. A UNICOMM instance is in one protocol mode at a time: powering the target block after the controller block leaves the controller's registers at 0. A second instance is a different pair of pads, and the chip has no internal path between pads. Test the controller's NACK path on an empty bus instead: an address nobody answers gives `HAL_ERROR` with the acknowledge-failure code in 13 of 13 checks, 3 of 3 logs. Logs: `am13e230/bench/logs/st-2026-12-08/t_i2c-nack-run1.txt`, `am13e230/bench/logs/st-2026-12-08/board-notes-2026-12-08.txt`.

### My STM32 code calls `HAL_DMA_Init` and the program stops in `__error__`. Why?

TI's layer asserts that `Init.Request` is 64 or less, and ST's `DMA_REQUEST_*` names are other numbers. A build with the companion (`--compat`) maps each ST name the chip has a trigger for to that trigger (`DMA_REQUEST_USART2_TX` to 61, `DMA_REQUEST_SPI1_RX` to 54, `DMA_REQUEST_ADC1` to 1, `DMA_REQUEST_MEM2MEM` to 0; a number up to 64 is taken as the chip's own) and gives `Init.Request` back unchanged. A name with no trigger on this chip (a DAC, a SAI, a timer request) returns `HAL_ERROR` with `ErrorCode` 0x100 (`HAL_DMA_ERROR_NOT_SUPPORTED`) and does not stop. `HAL_UART_Transmit_DMA`, `HAL_UARTEx_ReceiveToIdle_DMA`, `HAL_UART_Receive_DMA` and `HAL_SPI_TransmitReceive_DMA` ran with ST's `__HAL_LINKDMA` and ST's DMA channel handlers in 3 of 3 logs each, before and after the mapping. Logs: `am13e230/stm32g4-hal/compat/logs/board-2026-12-08-fix/t_dma_req-postfix-run1.txt` to run3, `t_spi_dma-postfix-run1.txt` to run3, `t_uart_dma-postfix-run1` to run3.

### Why did a 30 second ST timeout end after 21 seconds on the LP-AM13E230?

The SDK's blocking calls count CPU cycles in 32 bits: 21.5 s at 200 MHz and 17.2 s at 250 MHz. The companion turns the ST timeout in milliseconds into cycles. One that does not fit is cut to the longest finite wait (`0xFFFFFFFE` cycles) and the call returns `HAL_TIMEOUT` then; it no longer turns into the SDK's wait-forever value, which hung a call that was given 30 s. `HAL_MAX_DELAY` is still forever. For a longer wait, loop in the program over a call with a shorter timeout. The millisecond clock (`HAL_GetTick` in a build with the companion) is also read by the 1 kHz tick, so it does not lose a wrap when the program does not call it for 21 s: 30 s of `HAL_Delay` counted 30000 ms in 3 of 3 logs. Logs: `am13e230/stm32g4-hal/compat/logs/board-2026-12-08-fix/t_args-postfix-run1.txt` to run3 (words 12, 13 and 14); host test `am13e230/stm32g4-hal/compat/bench/host/test_timeout.c`.

### Why does `HAL_I2C_RegisterCallback` (or the ADC or timer one) return `HAL_ERROR`?

The companion keeps no function pointer for them: the callbacks are the `HAL_..._Callback` functions your program defines, which are called as in ST's HAL without registration. The generated stubs used to return `HAL_OK` and drop the pointer, so a program that registered a callback never heard from it. Define the callback by name. Log: `am13e230/stm32g4-hal/compat/logs/board-2026-12-08-fix/t_args-postfix-run1.txt` (words 8 and 9).

### The result words of a freshly flashed test read all zero. Is a second reset needed?

Not in 28 flash-then-reset runs on 2026-12-08 night (12 with `runtest.sh`, 16 with explicit steps, alternating five images, from a running and from a halted core): the first reset started the program every time. The cause of the earlier all-zero runs was not found. What was ruled out: GSC `VTOR_NS` (0 each time), the core's vector table offset (0), the reset cause (0x1D each time), the debug halt and reset-catch bits (`DHCSR` 0x01000001, `DEMCR` 0x01000000), and the flash caches (on, `FRD_INTF_CTRL` 6, and a new image still ran). RAM keeps its words through a CPU reset, so a result that is read must be one this run wrote: `runtest.sh` now zeroes the 32 result words before the reset, checks that word 0 carries the 0xD0DE tag, and when it does not, saves the state to `<log>.diag` and makes one more reset (the log says `retry`). Two failures in a row exit with status 6. If a `.diag` file appears, read its `VTOR_NS` and `RSTCAUSE` first. Logs: `am13e230/stm32g4-hal/compat/logs/board-2026-12-08-fix/` (all the `-postfix` runs started on the first reset).

### How do you find the end of a UART message with DMA on the LP-AM13E230?

Count the bytes. With a one-entry FIFO threshold the DMA drains every byte at once and the UART's receive-timeout interrupt does not come, so watch the DMA's remaining count: no change for two 1 ms ticks is an idle line. Log: `am13e230/bench/logs/st-2026-12-08/board-notes-2026-12-08.txt`.

## DRV8376EVM motor bench

### Why did selecting AVDD at J2 stop useful motor drive?

Set J2 and J4 together. With J2 on AVDD and J4 on DIV, the current-sense zero and the current-limit threshold are both nominally AVDD/2, so an AVDD-only change can leave the driver without usable drive. The auxiliary current-limit connection did not behave as though it were tied to the divider; a measured DAC reference on that input restored drive. TI's [DRV8376EVM guide](https://www.ti.com/lit/ug/slvud20/slvud20.pdf), figures 2-6, 2-8 and 4-2, identifies the pins.

### What happens if a voltage check fails, and does a pass prove the motor is repaired?

An out-of-range measured-reference check rejects the trial before drive enable and restores the reference configuration. Diagnose the failed preflight before another attempt. A passing voltage or a dark fault LED alone does not prove a repair. The recovery was checked by six current-response tests followed by two bounded trapezoidal runs with consecutive forward Hall travel and no fault.

### Can the TI SDK or InstaSPIN example run the DRV8376EVM directly?

Use the AM13 three-shunt Hall FOC example as the nearest controller-compatible starting point, with the DRV8376 board adaptation in `foc-drv8376`. The supplied AM13 examples target different power boards. TI's DRV8376EVM demo targets the F280049C controller, so its binary cannot run on the AM13. InstaSPIN/FAST and TI Tune are available in the AM13 SDK; they still require a working voltage/current and gate-driver interface.

### Why does the FOC port need a separate commissioning entry point?

 TI's normal startup enables the gate driver and performs calibration before the run command. The commissioning entry point keeps DRVOFF high and PWM forced low through calibration, then lets the run start only after the guard checks pass.

### Can you read the DRV8376 fault registers over SPI?

 Only the DRV8376S variant exposes SPI registers. The photographed bench chip is marked DRV8376H, whose settings come from hardware pins and resistors. Neither variant provides I2C. The H variant reports an aggregate nFAULT signal; it cannot return a register identifying the fault. See TI's [datasheet](https://www.ti.com/lit/ds/symlink/drv8376.pdf), sections 7.3.3 and 8.

### Did TI's FOC software run on this setup?

Yes, unloaded. TI initialization, comparator calibration and ADC offset calibration ran, and TI's three-shunt Hall FOC then drove the motor closed loop (one motor, 12.4 V, no load) on the Halls, and with the FAST and ESMO observers in place of them. Loaded starts, speeds below about 20 Hz and reversals are not run.

### Why are pulse commands rejected after sleep/wake clears nFAULT?

 Driver reset and MCU PWM trip latches are separate. The initial commissioning log had `fault=0` with `trip=458752`: the driver indication cleared while motor-stop, driver-fault and comparator latches remained set. Pulse commands reject retained fault trips. Leave drive stopped while diagnosing the original fault; clearing a latch alone is not evidence that its cause is gone.

### Why do phase A commands appear on the channel called C?

Use PA29 for phase A, PA30 for B and PA27 for C. TI's DRV8376EVM header table lists the A and C current-sense pins the other way round from its schematic. Six line-vector tests matched the schematic. Check the labels in any ported ADC code.

### Why did the old Hall table stall after the driver fault was resolved?

 It no longer matched the present phase/Hall relationship. A slow open-loop field sequence supplied a new candidate table, which then produced consecutive forward rotation in two bounded trials. The exact earlier physical action that changed the relationship is unproven. Keep the table with its wiring state.

### Why sample current after the short source pulse ends?

 The sink low-side transistor still carries recirculating winding current. Sampling at least seven microseconds after enabling it allows the driver's worst-case amplifier turn-on and settling delay. An early ADC conversion can be fresh while its analog source is not settled. The recorded maximum is a sampled recirculation-current deviation, not the instantaneous ON-current peak.

## CAN FD (MCAN)

### MCAN frames written to the last transmit elements of 8 never come back in internal loopback on the LP-AM13E230. Why?

The message RAM is 1 kB, and 8 transmit and 8 receive elements of 72 bytes need 1.1 kB; the last two elements fail with 64-octet frames and the last one with 8-octet frames, with no error from the driver. Keep the total at 14 elements of 72 bytes or fewer (`ports/libcanard-am13/diag/RESULT.md`, `ports/libcanard-am13/diag/logs/run1.txt`, `ports/libcanard-am13/logs/diag-tx-rx-8-8-elements.txt`).

## ChibiOS

### The ChibiOS semaphore benchmark scores about half the per-MHz rate of the STM32G4 report

41.5 cycles per wait and signal pair, and `-flto` is slower. The cause was not found. (`ports/chibios-am13/logs/rt3.txt`, `ports/chibios-am13/logs/compare-g4-lto.txt`)

## probe-rs target file

### probe-rs says the chip was not found in the list of known targets

`probe-rs chip info` takes no `--chip-description-path` in 0.32.0; use `read`, `download` or `verify` with the option (`ports/probe-rs-targets-ti/logs/probe-rs-cli-syntax.txt`).

## Updating over the serial port

### The reset test says `reset never fired` in 6 of 28 tries. What do I do?

Rerun it. Those updates finished, so count them as completed updates, not cuts (`ports/uart-update-am13/logs/reset-test.txt`).

### Is there a way to update firmware over the serial port without NONMAIN writes or buttons?

Yes. Use your own bootloader and two slots; the ROM BSL and the bank swap need a button press or NONMAIN BCR flags. See `ports/uart-update-am13/README.md`.

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-23. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- State "deep-sleep lockout": Deep-sleep lockout: an image in STANDBY0 with only the watchdog interval timer as wake source never wakes; every connect fails (DSLite -613, -6310, -6311; OpenOCD -613; all access ports stalled behind DPIDR 0x6ba02477) (`ports/msp430-to-mspm0/lpm3-wake/PORT.md`, `docs/remote-board-recovery.md`, 2026-10-21)
- State "boot fault after a cut write": Boot fault after an interrupted write or an erased vector table (CFG-AP BOOTDIAG 0x08000007) (`am13e230/AGENTS.md`, 2026-10-22)
- State "restart sent while running": restart sent while the target was running in CCStudio: error -614 on every read (`am13e230/AGENTS.md`, `am13e230/FAQ.md`)
- State "Digital Lab write stopped": Digital Lab write stopped while loading its RAM helper (block write stopped at 0x30000400): every connect then fails (OpenOCD could not attach; DSLite error -614) (`am13e230/bench/digital-lab-browser/run-2026-11-12.md`, 2026-11-12)
- State "no SWD after a Zephyr image": No SWD header after the Zephyr hello image (2026-11-13): DSLite, TI's scripting and frl fail (Error -615, FRL-E006), also with nRST held (`am13e230/data/logs/recovery/2026-11-18-swd-615.md`, `portability/zephyr-drivers/m33/README.md`, 2026-11-18)
- State "OpenOCD restore fails": frl restore through OpenOCD failed in 2 of 3 restores on 2026-12-13 and about 1 time in 3 on 2026-12-05, with a one-bank or a two-bank image running: the flash driver reads DID as 0x00000000 on its first read after reset halt, and a second try can time out erasing sector 0. DSLite still connects. frl restore now repeats the write twice and then writes through DSLite (`tools/frl/logs/2026-12-13-faults/am13-restore-cycle-1.txt`, `tools/frl/logs/2026-12-13-faults/am13-restore-cycle-2.txt`, `am13e230/bench/logs/restore-did-2026-12-05/restore-try1.txt`, 2026-12-13)
- State "OpenOCD reads zero idcodes": frl identify, backup and restore ended FRL-E006 (OpenOCD read zero idcodes: IR capture error, Invalid ACK) while the nanoMODBUS image ran, 3 of 3 restores on 2026-12-13, at every connect step (as configured, under reset, 1000 and 100 kHz). DSLite connected. Cause not found: the image does not sleep and uses no debug pin; a DSLite memory read, a wait of 46 s and xds110reset toggle did not bring OpenOCD back. frl restore now reads the identity and writes main flash through DSLite on this route, reads back through DSLite and compares; frl identify and frl backup still stop here, and xds110reset toggle, assert and deassert after the restore let them attach again (`tools/frl/logs/2026-12-13-faults/am13-attach-e006-reproduced.txt`, `tools/frl/logs/2026-12-13-faults/am13-attach-fallback-cycle-1.txt`, `tools/frl/logs/2026-12-13-faults/am13-attach-fallback-cycle-2.txt`, `tools/frl/logs/2026-12-13-faults/am13-attach-fallback-cycle-3.txt`, `ports/nanomodbus-am13/logs/restore.txt`, 2026-12-13)
- State "-614 after a DSLite write": after a DSLite write that verified, the reset failed with Error -614 and the chip stopped answering: every DSLite and OpenOCD connect fails, the boot diagnostic reads 0x07, the console is silent. The image written passes the preflight check, and writing a known-good image and then the backed-up image under a wait-for-debug hold (both verified, NONMAIN identical to the backup) left it stuck, so the image alone is not the cause; the cause is not known. The write that locked it used DSLite with its own reset and run flags (-r 1 -u); about 30 later writes with no reset flag, each followed by xds110reset -a toggle -d 100, did not lock it (a finding, not a proven cause). The 2026-12-08 boot loop had a stale GSC VTOR_NS; that register was not read on 2026-12-07 (`am13e230/bench/logs/recovery-2026-12-07/openocd-attach-examination-failed.txt`, 2026-12-07)
- State "stale VTOR_NS boot loop": Boot loop with a stale GSC VTOR_NS (0x40047B84 read 0x20000000, the SRAM base, all zero): every reset fetches SP 0 and PC 0, the core locks up (RSTCAUSE 0x15) and resets again. frl identify answers (DPIDR 0x6ba02477) but every core attach fails (OpenOCD Examination failed, FRL-E006), AP0 does not answer, PWRAP DPREC0 toggles 0x00600003/0x00620003, BOOTDIAG 0x07. It survives SYSRST, BOOTRST, a software POR (SYSCTL RESETLEVEL 3), an XDS110 reboot and a hub-port power-off; a USB unplug clears it. Seen after a DSLite write with -r 1 -u (Error -614), 2026-12-07; the write is the likely source, not proven (`am13e230/bench/logs/recovery-2026-12-08/README.md`, 2026-12-08)
- State "probe off the USB bus": Probe off the USB bus: the XDS110's hub port reads `0101 power connect []` in uhubctl (attached, not enabled, no name), macOS lists no device there, and DSLite, OpenOCD and frl detect cannot find the board. The probe's own microcontroller is hung; the chip was never reached. Trigger not found (other probes on the same hub were in use) (`am13e230/bench/logs/recovery-2026-12-14/README.md`, 2026-12-14)
- State "probe half on the USB bus": Probe half on the USB bus: its hub port reads `0103 power enable connect [0451:bef3]` in uhubctl (enabled, no name), macOS still lists the probe with its serial and both serial ports, but xdsdfu shows `<<Unknown>>`, DSLite answers Error -260 and frl identify fails (FRL-E006). No debugger process held it. No image had been written; the chip was never reached. First seen 2026-12-21 14:12, six minutes after the lab's own `tools/energytrace/etcap.py --list` (the version that loaded TI's EnergyTrace driver and opened every XDS110 in serial order) hung and was killed; this probe's serial sorts first. The same command hung again at 15:03 and the next probe in order (LAUNCHXL-F2800137) read blank at 15:06. A strong inference, not repeated. `--list` no longer loads TI's driver (`am13e230/bench/logs/recovery-2026-12-23/README.md`, `docs/research/bench-postmortem-2026-12-23.md`, 2026-12-21)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

**State: deep-sleep lockout**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Hold S5 (BSL invoke), tap S1 (nRST), release S5; then flash the restore hex and read the first 64 bytes back (for the deep-sleep lockout) | hands | proven | 2026-10-24 |

Do not: uhubctl power-off of the probe port, 2 s, 20 s and 150 s (on two hubs; 15 s on the second) (the probe came back, the chip stayed stalled; this board keeps power: a probe in DFU mode stayed in DFU mode through a 30 s off of the port on 2026-12-08; `ports/msp430-to-mspm0/lpm3-wake/PORT.md`, `docs/remote-board-recovery.md`, 2026-10-21).

<details>
<summary>Also tried, did not work (3)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| xds110reset toggle and assert (deep-sleep lockout: the target never printed again) | remote | failed | `ports/msp430-to-mspm0/lpm3-wake/PORT.md`, 2026-10-21 |
| Connect under reset, and a hand-written OpenOCD connection, within 3 s of the probe appearing; 80 fast connects in a row | remote | failed | `ports/msp430-to-mspm0/lpm3-wake/PORT.md`, `docs/remote-board-recovery.md`, 2026-10-21 |
| Unplug USB and replug (the probe enumerated, the chip still did not answer) | hands | failed | `docs/remote-board-recovery.md`, 2026-10-21 |

</details>

**State: boot fault after a cut write**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Wait-for-debug (SPREC/DPREC0 sequence at AP 4 from CCStudio's own log) (for the boot-fault lockup and, with a write of 0 to GSC VTOR_NS and a debug system reset, the stale VTOR_NS boot loop (2026-12-08); it needs the CS_DAP, which the deep-sleep lockout does not give (Error -613)) | remote | proven | `am13e230/AGENTS.md`, `mspm33c321a/AGENTS.md`, 2026-10-22 |
| Digital Lab: Connect, then Put back what was there with the saved .json (Connect holds the chip in its reset handler with wait-for-debug, names it, and the put back writes only what differs) (for the boot fault after a write that was cut off; flash then matched a desktop backup) | remote | proven | `am13e230/bench/digital-lab-browser/run-2026-11-12.md`, 2026-11-12 |

**State: restart sent while running**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Unplug and replug USB after a restart sent while running (error -614 case) | hands | proven | `am13e230/FAQ.md`, `am13e230/AGENTS.md`, date not recorded |

**State: Digital Lab write stopped**

No proven method is recorded.

<details>
<summary>Also tried, did not work (3)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| xds110reset toggle after the Digital Lab write stopped (DSLite still -614) | remote | failed | `am13e230/bench/digital-lab-browser/run-2026-11-12.md`, 2026-11-12 |
| Put back from the Digital Lab page after its own write stopped (before the fix: the page could not name the board, so it offered no put back) | remote | failed | `am13e230/bench/digital-lab-browser/run-2026-11-12.md`, 2026-11-12 |
| uhubctl 12 s power cut of the probe's hub port (0-1.4.4 port 4) after the Digital Lab write stopped (the probe came back, DSLite still -614: the fault was in the chip) | remote | failed | `am13e230/bench/digital-lab-browser/run-2026-11-12.md`, 2026-11-12 |

</details>

**State: no SWD after a Zephyr image**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| TI OpenOCD with a plain SWD target at 100 kHz (am13e230/tools/attach_slow.sh <serial> <folder> to read; then flash write_image erase of the saved main flash with am13e230/tools/openocd-swd.cfg) (for the -615 after the Zephyr image: flash read twice, the saved image written back and read back identical, DSLite connected again. The write erases main flash, so back the board up first) | remote | proven | `am13e230/data/logs/recovery/2026-11-18-swd-615.md`, 2026-11-18 |

**State: OpenOCD restore fails**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| DSLite flash of a hex file made from the backup's main-flash.bin (base 0), then a read-back compare before the board runs (frl restore does this itself after three failed OpenOCD tries, for the failed OpenOCD restore (`unexpected manufacturer ID in DID=0x00000000`, then `Timeout waiting for flash command completion`): the forced DSLite write read back identical to the backup. By hand, make the hex from main-flash.bin (base 0), write it with no -r or -u and compare the read-back before the board runs. After reset halt the first read of 0x60111004 returns 0 in about 1 session in 3; one extra read of it before `flash probe 0` is not a fix. The cause is not traced) | remote | proven | `tools/frl/logs/2026-12-13-faults/am13-forced-dslite-fallback.txt`, `am13e230/FAQ.md`, `am13e230/bench/logs/restore-did-2026-12-05/restore-try1.txt`, 2026-12-13 |

**State: -614 after a DSLite write**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Unplug USB for 5 s and replug, after a verified write whose reset failed with Error -614 (frl identify answered again at once (DEVICEID 0x0000002F); the flash held the backed-up image written under the wait-for-debug hold) | hands | proven | `am13e230/bench/logs/recovery-2026-12-07/openocd-attach-examination-failed.txt`, 2026-12-07 |

<details>
<summary>Also tried, did not work (1)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| wait-for-debug hold, then a DSLite write of a known-good image and of the backed-up image (both writes verified; the chip was still stuck after release. xds110reset also did nothing) | remote | failed | `am13e230/bench/logs/recovery-2026-12-07/openocd-attach-examination-failed.txt`, 2026-12-07 |

</details>

**State: stale VTOR_NS boot loop**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Wait-for-debug (SPREC/DPREC0 sequence at AP 4 from CCStudio's own log) (for the boot-fault lockup and, with a write of 0 to GSC VTOR_NS and a debug system reset, the stale VTOR_NS boot loop (2026-12-08); it needs the CS_DAP, which the deep-sleep lockout does not give (Error -613)) | remote | proven | `am13e230/AGENTS.md`, `mspm33c321a/AGENTS.md`, 2026-10-22 |
| Wait-for-debug hold, then GSC VTOR_NS (0x40047B84) set to 0 and a debug SYSRST (PWRAP DPREC0 /= 0x20000, SPREC /= 1) (am13_vtor_fix.sh <serial> <folder>) (for the stale VTOR_NS boot loop. Nothing written to flash, no mailbox command. The chip then booted on its own (RSTCAUSE 0x1A), plain OpenOCD attach 3 of 3, and again 3 of 3 after OpenOCD reset run (that is a CPU reset, RSTCAUSE 0x1D, and it leaves the program in its default handler; a debug SYSRST runs it cleanly). Ran once) | remote | proven | `am13e230/bench/logs/recovery-2026-12-08/README.md`, `tools/recovery/am13_vtor_fix.sh`, 2026-12-08 |
| Wait-for-debug hold, then VTOR 0, MSP and PC from flash words 0 and 1, run (am13_kick.sh <serial> <folder>) (for the stale VTOR_NS boot loop, until the next reset: plain attach 3 of 3, twice (the loop came back after a debug SYSRST in between)) | remote | proven | `am13e230/bench/logs/recovery-2026-12-08/README.md`, `tools/recovery/am13_kick.sh`, 2026-12-08 |

Do not: uhubctl power-off of 0-1.4.4 port 4 for 30 s, USB3 twin included (the probe, left in DFU mode before the cut, came back still in DFU mode: its MCU never lost power, so this port does not cut VBUS. uhubctl -a on then hung on the DFU device and had to be killed; `am13e230/bench/logs/recovery-2026-12-08/README.md`, 2026-12-08).

<details>
<summary>Also tried, did not work (2)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| SYSCTL BOOTRST (RESETLEVEL 1) and software POR (RESETLEVEL 3, RESETCMD 0xE4000001) from a wait-for-debug halt (the reset ran (the link dropped) and the boot loop came back each time) | remote | failed | `am13e230/bench/logs/recovery-2026-12-08/README.md`, 2026-12-08 |
| XDS110 reboot (xdsdfu -m, then xdsdfu -i <index> -s <same serial> -r; the probe has no reset without a write) (probe came back in Runtime with its serial; the chip still looped, so no probe-held pin keeps it) | remote | failed | `am13e230/bench/logs/recovery-2026-12-08/README.md`, 2026-12-08 |

</details>

**State: probe off the USB bus**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Unplug the board's USB cable for 10 s and replug, for the probe off the USB bus (2026-12-14: the replug brought the probe back by name after six remote routes had failed; main flash and NONMAIN, each read twice, then matched the day's backup. Also the fix on 2026-10-09 (first hub)) | hands | proven | `am13e230/bench/logs/recovery-2026-12-14/README.md`, `am13e230/bench/logs/recovery-2026-12-14/replug-readback.txt`, 2026-12-14 |
| Unplug the board's USB cable for 10 s and replug, for the probe half on the USB bus (probe answered by name again after the requested cable pull (not witnessed); main flash and NONMAIN, each read twice, equal the 2026-12-20 backup. Also covers the probe off the USB bus after a port cycle) | hands | proven | `am13e230/bench/logs/recovery-2026-12-23/README.md`, `am13e230/bench/logs/recovery-2026-12-23/replug-readback.txt`, 2026-12-23 |

Do not: uhubctl power-off of 0-1.4.4 port 4 for 30 s, USB3 twin included (the probe, left in DFU mode before the cut, came back still in DFU mode: its MCU never lost power, so this port does not cut VBUS. uhubctl -a on then hung on the DFU device and had to be killed; `am13e230/bench/logs/recovery-2026-12-08/README.md`, 2026-12-08); uhubctl 5 s cycle of the probe's hub port (0-1.4.4 port 4), three times, and 60 s off then on (for the probe off the USB bus: the port came back at `0101` with no name each time; the port does not cut VBUS, so the hung probe never lost power; `am13e230/bench/logs/recovery-2026-12-14/README.md`, 2026-12-14).

<details>
<summary>Also tried, did not work (2)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| uhubctl 5 s cycle of the whole sub-hub from its parent port (0-1.4 port 4) (for the probe off the USB bus: the three other probes on the sub-hub came back by name, this port went to `0103 power enable connect []` (enabled, no descriptors) and fell back to `0101`) | remote | failed | `am13e230/bench/logs/recovery-2026-12-14/README.md`, 2026-12-14 |
| USB port reset sent to the probe's port alone (hub class request SET_FEATURE PORT_RESET, three times) (for the probe off the USB bus: the port enables at full speed each time, macOS still reads no device, so the cable and port work and the probe's firmware answers nothing) | remote | failed | `am13e230/bench/logs/recovery-2026-12-14/README.md`, 2026-12-14 |

</details>

**State: probe half on the USB bus**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Unplug the board's USB cable for 10 s and replug, for the probe half on the USB bus (probe answered by name again after the requested cable pull (not witnessed); main flash and NONMAIN, each read twice, equal the 2026-12-20 backup. Also covers the probe off the USB bus after a port cycle) | hands | proven | `am13e230/bench/logs/recovery-2026-12-23/README.md`, `am13e230/bench/logs/recovery-2026-12-23/replug-readback.txt`, 2026-12-23 |

Do not: uhubctl 5 s cycle of the probe's hub port (0-1.4.4 port 4), then 45 s off and on, for the probe half on the USB bus (it made it worse: the port fell to `0101 power connect []`, macOS dropped the probe and its serial ports. The port does not cut VBUS, so do not cycle it for this state; the cable has to be pulled; `am13e230/bench/logs/recovery-2026-12-23/README.md`, 2026-12-23).

**State: not tied to one state**

No proven method is recorded.

Do not: xds110reset (toggle, assert) for any state on this LaunchPad (the probe's reset line does not reach the chip's NRST on this board revision: the console counter ran straight through a toggle (2026-12-13), and TI says so (E2E thread 1703670: wire J12's reset pin to J2-16; fixed in board revision B). Skip this step until the jumper is fitted. With the jumper, NRST low for more than 1 s is a power-on reset (TI SDAA226); `ports/nanomodbus-am13/logs/probe-reset-test.txt`, `docs/research/bench-postmortem-2026-12-23.md`, 2026-12-13).

USB hub ports recorded for this board:

- The probe's hub port power cut not checked, 2026-10-09. A 5 s cycle, then 15 s off, left the AM13 probe on the bus without enabling it (Error -260); the cable had to be pulled.
- The probe's hub port does not cut power, 2026-10-21. A 15 s power-off of the probe port: the hub reported the port off and the neighbor kept running, but the chip stayed stalled, so the board most likely kept power; the L1306 on its own port did restart.
- The probe's hub port does not cut power, 2026-12-08. Measured 2026-12-08: an XDS110 in DFU mode stays in DFU mode through a 30 s power-off of the port (USB3 twin 1-2.4.4 included), so VBUS stays up. A DFU-mode probe is a VBUS test for any hub port.
- The probe's hub port does not cut power, 2026-12-14. 2026-12-14: with the AM13 probe hung at `0101 power connect []`, a 60 s off, 5 s cycles, a cycle of the parent port and a port reset all left it hung; the other three probes on the sub-hub re-enumerated after the parent-port cycle.

Restore: frl restore <backup folder> --probe <probe serial> (OpenOCD program and verify, two repeats on the DID and erase-timeout failures, then DSLite from a hex of the backup; read back and compare). Regions: main flash; NONMAIN read only. (`tools/frl/logs/2026-12-13-faults/am13-restore-cycle-5.txt`, `tools/frl/logs/2026-12-13-faults/am13-forced-dslite-fallback.txt`)

<!-- recovery:end -->
