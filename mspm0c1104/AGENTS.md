# AI assistant notes for the TI LP-MSPM0C1104 LaunchPad development kit

The 1 kB of RAM decides almost everything: standard CoreMark, Dhrystone, a 256-point FFT and every room-occupancy model built here do not fit, and a one-task FreeRTOS blink leaves 16 bytes of RAM spare. This file is the short list of traps and limits, each item from runs on one board unless it says otherwise.

Terms: [docs/vocab.md](../docs/vocab.md) and the [LP-MSPM0C1104 FAQ](FAQ.md) in the Fox Red Labs repo. In short: **SysConfig** is TI's tool that writes a chip's pin and clock setup code; **DriverLib** is TI's C library for the chip's parts; **SysTick** is the Arm core's built-in timer; **hard fault** is the chip's crash stop; **Embench** is a set of 19 small test programs; **NONMAIN** is the flash area that holds the chip's boot settings. 1 kB = 1,024 bytes. Checked 2026-10-08 on an Intel Mac, macOS 15.7, with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.26.3, xPack OpenOCD 0.12.0 and UniFlash 9.6.0, on one LP-MSPM0C1104 (probe firmware 3.0.0.26).

**How to use it.** Copy this file into the top folder of your own project as `AGENTS.md`. Most coding assistants read that name; for one that reads `CLAUDE.md`, copy it under that name or add the line `@AGENTS.md` to your `CLAUDE.md`. Paths below in backticks starting `mspm0c1104/` or `data/` are in the Fox Red Labs repo; they are not in your copy, and links in this file only work inside that repo.

## The board

| Part | Fact |
|---|---|
| Chip | MSPM0C1104: Arm Cortex-M0+ at 24 MHz, no PLL (`data/results/mspm0c1104.csv`) |
| Memory | 16 kB flash, 1 kB RAM (`mspm0c1104/README.md`) |
| Not on the chip | No FPU, no DAC, no math accelerator, no AES block; hardware CRC-16 only, no CRC-32 (`data/results/mspm0c1104.csv`) |
| SysTick | Does nothing: its registers read `0 0 0 0` and writes do not stick. Time with TIMG8 as a free-running 16-bit counter on the CPU clock (`DL_TIMER_CLOCK_BUSCLK`, wraps every 66k cycles) (`mspm0c1104/FAQ.md`) |
| LED | Red LED1 on PA22; TI's guide ties that pin to board version E3 or later, version E2 uses PA4 (`mspm0c1104/FAQ.md`) |
| Serial | UART0 PA27 (TX) and PA26 (RX), through shunts on header J101 rows 3 and 4 (`data/results/mspm0c1104.csv`) |
| Debugger | XDS110 on the board, USB; the probe used here shipped on firmware 3.0.0.26 (`mspm0c1104/FAQ.md`) |

## Start here

| Step | This board |
|---|---|
| Tools | MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.26.3, xPack OpenOCD 0.12.0-7 or later (the first with `ti_mspm0.cfg`), UniFlash 9.6.0 (`mspm0c1104/README.md`) |
| Probe serial | `ls /dev/cu.usbmodem*`, or `xdsdfu -e` from CCStudio's `ccs_base/common/uscif/xds110/` folder |
| Back up | No `backup.py` recipe. Plan used on this board: with OpenOCD attached and halted, `dump_image backup-flash.bin 0x0 0x4000` (all 16 kB), read twice and compared with `cmp`. The shipped image is in `mspm0c1104/data/oob-flash.bin` |
| Build TI's blink | `cp -R <SDK>/examples/nortos/LP_MSPM0C1104/driverlib/gpio_toggle_output .` then `../mspm0g3507/mcu-bench/sdk-common/sdkmake.sh gpio_toggle_output/ticlang` (3.1 to 4.3 s) |
| Flash | `openocd -f interface/xds110.cfg -c "adapter serial <serial>" -c "adapter speed 2500" -f target/ti_mspm0.cfg -c init -c "reset halt" -c "program gpio_toggle_output/ticlang/gpio_toggle_output.out verify" -c "reset run" -c shutdown` (0.6 s at 2.5 MHz, 1.3 s at the default 100 kHz; DSLite took 5.2 to 5.6 s). Programming and verifying the 424-byte blink took 0.58 to 0.60 s per call over the XDS110 at 2.5 MHz, and read back of all 16 kB 0.51 to 0.56 s (`ports/swd-production-c1104/logs/cycles-summary.txt`, 2026-12-14) |
| Check | `python3 tools/check/blink.py --board mspm0c1104 --probe <serial>` |
| Restore | `program backup-flash.bin 0x0 verify` then `reset run` in the same OpenOCD form, then read back and `cmp` |

The pattern is the delay in `gpio_toggle_output.c`. The shipped demo blinks too, so a pin read is the proof (`data/results/mspm0c1104.csv`).

## If you see this

| What you see | Cause | Do this | Check |
|---|---|---|---|
| `Example requires Rev E3 or later of the MSPM0C1104 LaunchPad` (SDK README), or a dark LED after a good flash | A version E2 board wires the LED to PA4; the example toggles PA22 (E3 and later) | Change the pin in `gpio_toggle_output.syscfg`, or watch J1 pin 8. Jumper J7 must be on | The pin toggles |
| FreeRTOS tasks never wake, no tick | SysTick does nothing on this chip | Put the tick on TIMG14 at 24,000 counts per tick, replacing the port's weak `vPortSetupTimerInterrupt` (`mspm0c1104/freertos/fr_common.c`) | A task runs on schedule |
| A second FreeRTOS task does not link | Asserts and the stack-overflow check are on | Turn both off; two tasks plus idle ran in 0.97 kB (`mspm0c1104/freertos/README.md`) | Link succeeds |
| Hard fault in `core_bench_list`, stack pointer `0x1FFFFF30` (reduced CoreMark with 400 or 200 B data) | Cause not found; the whole stack is used | Report no CoreMark score for this chip from these builds | Not fixed |
| A register write right after `PWREN` reads back 0 | The peripheral is not up yet: lost at 0 or 1 `nop`, kept at 2 to 8 (TIMG14, 24 MHz) | Wait 4 or more bus clock cycles after `PWREN` (SLAU893C 2.2.6) | Read the register back (`mspm0c1104/FAQ.md`, 2026-12-31) |
| UART wrong at 4 to 4.5 and 6.4 Mbaud, silent at 9 and 12 Mbaud | Not traced | Test your exact rate; 8 Mbaud (24 MHz / 3) was right | Echo matches |
| LED already blinking before the first flash | The shipped demo blinks about every 0.5 s | Sample the pin every 25 ms or faster | Toggles seen |
| `Warning: A firmware update is required for the XDS110 probe. The current firmware is version 3.0.0.26` | The probe shipped on old firmware | DSLite still flashes and verifies; OpenOCD printed nothing. Update only if a tool refuses | Flash verifies |
| `OpenOCD: Unknown param: -tap` from `dap create c1104.dap -tap c1104.cpu` | The OpenOCD build here (xPack 0.12.0+dev-02228) renamed the option | Use `-chain-position c1104.cpu` with `-f interface/xds110.cfg`; no CMSIS-DAP build needed. Use `-f target/ti_mspm0.cfg`, not `target/ti/mspm0.cfg`. The `-tap` failure itself was not logged; the working form is. | `recover_halt.tcl` reports DHCSR 0x03030003 and DFSR 0x8, 3 of 3 runs (`ports/swd-production-c1104/logs/recover1-halt.log`, 2026-12-14) |
| `Could not find MEM-AP` after running a ported G3507 example (`tima_timer_mode_pwm_dead_band`, 2026-10-24) | Boot loop: BOOTDIAG cycles (0x07 = nested exception) and the loop resets the debug logic, so `recover_halt.tcl`, the DSSM wait-for-debug and power-AP holds do not stick | DSSM factory reset (command 0x020A; erases main flash, NONMAIN to defaults; approval first), write `mspm0c1104/data/oob-flash.bin` back, then start with an nRST board reset. The recovery table at the end of this file has the sequence | PA22 toggles every 498 ms (2026-10-24) |
| Program stops in the default handler after the first `HAL_FLASHEx_Erase` (ICSR vector 3, stacked pc inside the RAM erase routine), or the layer's flash call returns `HAL_ERROR` with `HAL_FLASH_GetError()` 7 | The stack overflowed its size and overwrote DriverLib's RAM copy of the flash routine, which the linker puts just below the stack (a read of the RAM at 0x200002A0 showed return addresses where the code should be, 2026-12-08) | Raise the stack with `FR_STACK=312` (the program must still fit 1 kB) or cut stack use; add a stack paint check (`T18 stack.headroom` in `test/small/selftest_small.c`). The layer now refuses the flash call when the RAM copy is damaged | Erase, program and read back of sector 15 passed in 3 of 3 logs (`portability/shim/stm32hal_on_mspm0/logs/mspm0c1104/selftest_small-postfix-run1.log`, T12, T18) |
| `region `.sysmem` ... will not fit` linking a program that calls `printf` | TI's library `printf` brings a 2 kB heap; the chip has 1 kB | Use the layer's own `printf` (`stm32_hal_small.c`, `build.sh` links it) | UART_Printf links at 5.9 kB of flash and 740 of RAM |
| `HAL_Delay` hangs on a bare build | SysTick does nothing on this chip | The layer's tick is TIMG14 (`stm32_hal_tick_timer.inc`) | `HAL_Delay(100)` takes 101 ticks (`portability/shim/stm32hal_on_mspm0/logs/mspm0c1104/selftest_small-run1.log`, T3) |
| Output pin driven in the data register but the pad stays low, PINCM reads 0 | Another chip's pin table: this chip's PINCM numbers skip (PA22 is PINCM23, PA3 and PA21 have none) | `boards/mspm0c1104/fr_pincm.h` | GPIO row passes (T1) |
| A ported ST example (`st_tim_timebase`) flashes, reads back and prints nothing; a halt shows xPSR `0x21000003`, ICSR `0x00420003` and the stack pointer inside `.bss` (`0x20000228`, stack `0x20000300` to `0x20000400`) | The 256-byte stack overflowed: the layer's own RAM grew after 2026-12-08 (`.data` is 0x17C, 0x341 of 0x400 bytes used), which left the example less room | Fixed 2026-12-12: the small-chip build leaves the larger families' fields out of `RCC_OscInitTypeDef` and `RCC_PeriphCLKInitTypeDef` (ST's code holds them on the stack: frames of 256 and 800 bytes before, 160 and 240 after); build `st_tim_timebase` with `FR_STACK=416` and `st_lptim_pulsecounter` with `FR_STACK=520` (`examples/run_st_small.sh` does). Halt and read SP against the map before blaming the console; `-fstack-usage` on the build lists each frame | 3 of 3 runs each after the fix, self-test 3 of 3 (`portability/shim/stm32hal_on_mspm0/logs/mspm0c1104/stack-fix-2026-12-12/`); before: `portability/shim/stm32hal_on_mspm0/logs/mspm0c1104/silent-cause-2026-12-12/try3-halt.txt`; the self-test image still boots and prints on the same board (`portability/shim/stm32hal_on_mspm0/logs/mspm0c1104/silent-cause-2026-12-12/try2-selftest_small.log`), 2026-12-12 |
| The linker map shows `.stack` 0x40 and a printf-style program misbehaves | SysConfig gives this chip a 64-byte stack; how much the self-test needs was not measured (it ran at 256) | Raise it: `FR_STACK=256` in `build.sh` | Self-test 12 PASS (`portability/shim/stm32hal_on_mspm0/logs/mspm0c1104/selftest_small-run1.log`) |
| `HAL_UART_Transmit_DMA` returns `HAL_ERROR` | The DMA here has one channel and no UART trigger | Use `HAL_UART_Transmit_IT` | T5 passes; T6 skips |
| EXTI never fires on PA22 (the LED pin) | ST passes pins as 16 bits and the vector is `GPIOA_IRQHandler`; pins above 15 are skipped | Use a pin from PA0 to PA15 (T2 on PA0 passes) | 5 callbacks for 5 edges |
| ST's `IWDG_Reset` (STM32CubeG0) prints nothing after its start and the watchdog never starts | The example first measures the LSI clock with a timer capture; the layer used to map no LSI capture, so the program waited inside `main` (seen halted in `main` on the L1306, 2026-12-08) | The layer now counts LFCLK with the frequency counter and answers ST's two captures (the G3519 stand-in); the example builds for this board, not run on it since, so use `HAL_IWDG_Init` from your own start-up until it is (the self-test's watchdog row passes) | `portability/shim/stm32hal_on_mspm0/logs/mspm0c1104/st_iwdg_reset-run1.log` stops after the trace line (logs from before the stand-in) |
| A program that flips a bit in its own code and never reports | A flash CRC test cannot report if the flipped bit is in the code that runs it | Inject the fault in unused flash instead | `ports/classb-c1104/logs/run-summary.txt` (flash.crc16 FAIL, 5 other tests pass) |

Traps shared with other boards: TRAPS.md.

## What fits and what does not

| Program | Result | Source |
|---|---|---|
| TI blink | 424 B flash, 64 B RAM, all stack | `data/results/mspm0c1104.csv` |
| Standard CoreMark | does not fit: 20.2 kB of code in 16 kB of flash, a 2.5 kB stack in 1 kB of RAM | `data/results/mspm0c1104.csv` |
| Reduced CoreMark (400 and 200 B data) | links, then hard faults; cause not found | `mspm0c1104/FAQ.md` |
| Dhrystone 2.1, 256-point q15 FFT | do not fit (arithmetic, not linked) | `data/results/mspm0c1104.csv` |
| Embench-IoT | 9 of 19 link; 7 run and pass at -O2, 6 at -Os | `data/results/mspm0c1104.csv` |
| FreeRTOS V11.2.0, one task plus idle | 4.1 kB flash, 0.98 kB RAM | `mspm0c1104/freertos/README.md` |
| Room-occupancy models (636 to 32.8k parameters) | none link; the smallest needs about 1.2 kB of buffers | `data/results/mspm0c1104.csv` |
| BitNetMCU 1k handwriting model | runs, 10 of 10 test digits right, 7.2 kB of code, 804 B of RAM | `data/results/mspm0c1104.csv` |
| Zephyr | not supported: 1 kB of RAM, no Zephyr support | `data/results/mspm0c1104.csv` |
| Class B style self test (CPU registers, transparent March C- on 24 live words, hardware CRC-16 over the 16 kB of flash, clock against the 32 kHz oscillator, stack guard) | 2,432 B flash, 400 of 1,024 B RAM; 6 of 6 tests in 3 runs | `ports/classb-c1104/logs/run-summary.txt` |
| Crash-dump kit, default settings | fits and runs: 1.47 kB of flash and a 584-byte RAM block, 304 B left beside the example (arithmetic); 18 of 18 records kept, faults 1 to 3 named 9 of 9 | `ports/crashdump-mspm0/logs/final-mspm0c1104/SUMMARY.md` |
| Crash-dump kit, small settings (8 stack words, 160 B crash stack) | fits and runs: 1.39 kB of flash and a 392-byte block, 496 B left (arithmetic); the same 18 of 18 and 9 of 9; crash stack 116 of 160 B | `ports/crashdump-mspm0/logs/final-mspm0c1104/run-summary-small.txt` |

## What ran here

- Changed blink: 77 s from first command, tools installed, proof by pin read, not by eye (`data/results/mspm0c1104.csv`).
- GPIO store 2 cycles; interrupt latency 23 to 25 cycles (`data/results/mspm0c1104.csv`).
- ADC 1.0 million samples a second with TI's DMA example at 10 bits; 0.84 million at 12 bits (same file).
- Hardware CRC-16 over 256 bytes: 1.1k cycles, 3.0 times faster than a 256-entry table (same file).
- FreeRTOS task switch round trip 478 cycles, 19.9 us (`mspm0c1104/freertos/README.md`).
- SDK sweep: 90 of 91 examples build; 68 ordinary and 15 low-power examples ran without a crash (`data/results/mspm0c1104.csv`).
- Crash-dump kit: its cycle count reads 0 here because SysTick does nothing on this chip, so no time is claimed (`ports/crashdump-mspm0/logs/final-mspm0c1104/run-summary-default.txt`, `cycles=0`). The software reset keeps SRAM, so a `.noinit` record survives it (18 of 18 in each build). The stack-overflow test waits up to 60 s before it resets (`ports/crashdump-mspm0/logs/final-mspm0c1104/SUMMARY.md`).
- Not run: the CCStudio route, power, AI cost runs (`data/results/mspm0c1104.csv`).

## Check a blink without looking

After a flash, prove the LED pin is toggling through the debugger: `python3 tools/check/blink.py --board mspm0c1104 --probe <your probe serial>` from the repository root (xPack OpenOCD; it reads the GPIO registers for 3 s and never writes). PASS means an LED pin enabled as an output changed state; its pins come from TI's blink example for this board; it has not run on this board. This is the check to paste into a report.

<!-- ports:start (tools/render_ports.py) -->
## Ports that ran here

Code written for other chips and tools, brought to this board. The files to copy, the command and what you see for each are in `docs/ports.md`; the method and a prompt to port your own are there too. Works ran and did what it should; Runs in part names the part that ran.

| Port | Status | Result | Evidence |
|---|---|---|---|
| BitNetMCU in 1 kB of RAM on the LP-MSPM0C1104 | Works | The 1k handwriting model reads all 10 test digits right in 804 B of RAM on the LP-MSPM0C1104. | `docs/experiments/2026-10-08-mspm0c1104-1kb-ram.md` |
| Class B style self tests on the LP-MSPM0C1104 | Works | Six Class B style start-up checks (CPU registers, transparent March C- on live RAM, hardware CRC-16 over main flash, flipped-bit check, clock against the 32 kHz oscillator, stack guard) pass in 3 of 3 runs in 2.4 kB of flash and 0.4 kB of RAM on the LP-MSPM0C1104, and a flipped flash bit fails the flash check. | `ports/classb-c1104/README.md` |
| Crash-dump kit for Cortex-M0+ and Cortex-M33: five boards, LP-MSPM0C1104 to LP-AM13E230 | Works | An open crash-dump kit for Cortex-M0+ and Cortex-M33: on a HardFault it saves the stacked frame, r4 to r11, both stack pointers and the top stack words into .noinit RAM and resets; a Mac decoder names the function and line from the ELF and refuses an ELF that is not the build that crashed. On the Cortex-M33 boards LP-MSPM33C321A and LP-AM13E230 the record also holds the reason, and stack overflows are named: 12 kinds of fault, 36 of 36 named on each in 3 runs. On three Cortex-M0+ boards, 3 runs each: records kept 15 of 15 on the LP-MSPM0L2228 and 18 of 18 on the LP-MSPM0L1306 and LP-MSPM0C1104, null call, unaligned load and undefined instruction named 9 of 9 on each, wrong ELF refused every time. Cortex-M0+ size: 1.47 kB of flash and 584 bytes of RAM (392 bytes in the small build for 1 kB parts). | `ports/crashdump-mspm0/README.md` |
| Embassy async Rust on the LP-MSPM0C1104 | Works | Embassy's MSPM0 HAL runs two async tasks on the LP-MSPM0C1104's 16 kB flash and 1 kB RAM chip: 6.9 kB of flash and 448 B of static RAM, 200 of 200 UART command round trips right in each of 3 runs, 60 LED toggles in 30 s. | `ports/embassy-mspm0/README.md` |
| MSPM0 examples moved up and down the family | Works | MSPM0 examples move between family members with only the SysConfig device changed (SysConfig is TI's pin and peripheral setup tool): all 133 images that built and write nothing outside main flash and SRAM ran on the LP-MSPM0L1306. | `portability/README.md` |
| nanopb (Protocol Buffers) on the LP-MSPM0L1306 | Works | nanopb 0.4.9.3 encodes and decodes Protocol Buffers on the LP-MSPM0L1306 in 7.2 kB of flash and no heap: Google's Python protobuf library got 1,000 of 1,000 valid messages and 200 of 200 malformed frames right in each of 3 runs. | `ports/nanopb/README.md` |
| Programming an MSPM0C1104 over SWD from a Mac | Works | A Mac programs, verifies and starts an MSPM0C1104 over SWD in 0.58 to 0.60 s and reads all 16 kB back in another 0.51 to 0.56 s, in 3 of 3 cycles, and halts it at its first instruction through the power access port in 3 of 3 rehearsals. | `ports/swd-production-c1104/README.md` |
| ST's STM32 HAL on TI boards through one porting layer: MSPM0, MSPM33 and the layer's other targets | Works | ST's HAL and LL calls run on six more TI boards through one layer: ST's own example programs ran with no source line changed on the LP-MSPM0G3519, G5187, L2228, L1306, C1104 and LP-MSPM33C321A, each board's self-test passes in 3 logs and again on the merged layer (23, 36, 23, 15, 14 and 15 checks). | `portability/shim/stm32hal_on_mspm0/README.md` |
| STM32 UART DMA receive with idle-line interrupt (MaJerle stm32-usart-uart-dma-rx-tx) on TI boards | Works | MaJerle's STM32 UART DMA example answers every test packet at 115200 baud on the LP-MSPM0G3519, G5187, L1306, C1104 and MSPM33C321A. | `docs/experiments/2026-10-19-stm32-usart-dma-port-matrix.md` |
| Unity unit-test framework (v2.7.0) on the LP-MSPM0C1104 | Works | Unity v2.7.0, unchanged, runs its tests on the LP-MSPM0C1104 in 16 kB of flash and 1 kB of RAM: the framework is 915 bytes of flash and 136 bytes of RAM, a 91-test proof suite (every assertion family without float) fits at 15,320 bytes and prints the same 97 lines as the Mac, 564 of 564 host checks over 3 runs. | `ports/unity/README.md` |
| BoosterPack drivers (Educational MKII, Sharp128, Audio, Sensors MKII, NPU DSP) on LaunchPad kits of other families | Runs in part | Portable C cores for BoosterPacks ran: the Educational pack on the LP-MSPM0L1306 and LP-MSPM33C321A, the Sharp128 panel on the LP-MSPM0C1104, the Audio pack on the LP-AM13E230 and the Sensors pack on the LP-MSPM0G5187. The Educational, Sharp128 and Audio builds also build for the LP-MSPM0G3519, and the Educational and Sharp128 builds for the LP-MSPM0G3507. | `portability/boosterpacks/edumkii/RUN-LOG.md` |
<!-- ports:end -->

## Where the evidence lives

Start at `mspm0c1104/README.md`, then `mspm0c1104/FAQ.md` for each problem, and `data/results/mspm0c1104.csv` for every number. If this file gets something wrong on your board, correct the FAQ first.

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-14. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- State "reset loop": A program that faults before main (a write that stopped short): the fault handler faults too and the chip resets in a loop; MEM-AP is up only briefly. The chip has no ROM bootloader (TRM SLAU893C Table 1-6, no BSL support) (`docs/experiments/2026-10-19-mspm0c1104-lockout-root-cause.md`, `mspm0c1104/FAQ.md`, 2026-10-19)
- State "nRST left held": The probe left nRST held low after a connect under reset; every connect fails until it is released (`docs/experiments/2026-10-19-mspm0c1104-lockout-root-cause.md`, 2026-10-19)
- State "debug port answers, core never examined": Second lockout after the ported tima_timer_mode_pwm_dead_band: the debug port answers, BOOTDIAG cycles (0x07 = nested exception, CCStudio GEL) and the loop resets the debug logic too, so AP0 flickers and power-AP holds do not stick; restored 2026-10-24 by DSSM factory reset (`mspm0c1104/AGENTS.md`, 2026-10-24)
- State "debug port answers, core never examined": Third lockout after the ported smbus_smbus_controller (G3507 port): the debug port answers (DPIDR 0x6ba02477), the core is not examined (CPUID reads 0x0), the same signature as the second lockout; restored 2026-10-25 by DSSM factory reset, oob-flash.bin written back (2026-10-25)
- State "debug port answers, core never examined": Fourth lockout after the ported L1306 spi_controller_internal_loopback_poll (it passed preflight; SPI0 on PA2, PA11, PA16, PA18): repeated external reset, the debug port answers (DPIDR 0x6ba02477) and no MEM-AP is found; recovered the same day by the DSSM factory reset (0x020A), oob-flash.bin written and read back equal, nRST start, PA22 497 ms (2026-10-25)
- HAL flash erase hard-faulted: the stack overwrote DriverLib's RAM-resident flash routine (stack 256 bytes, the self-test needed about 376); cleared by a normal reflash, no erase of the chip (`mspm0c1104/FAQ.md`, `mspm0c1104/AGENTS.md`, 2026-12-08)
- State "probe in its update loader": the board's XDS110 probe sat in the firmware-update boot loader after `xdsdfu -s <serial> -m` was run with several probes plugged in: -s sets a serial and -m acts on the first probe found. The chip's flash was not touched (`cc35x1/build/zephyr-ti-fork/flash-2026-12-13/RESULT.md`, 2026-12-14)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

**State: reset loop**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| bench/recover_halt.tcl (wait-for-debug writes, vector catch, halt at first instruction), then program with OpenOCD (for the reset loop) | remote | proven | `mspm0c1104/bench/recover_halt.tcl`, `docs/experiments/2026-10-19-mspm0c1104-lockout-root-cause.md`, 2026-10-19 |

**State: nRST left held**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Check OpenOCD's nRESET line; if 0, adapter deassert srst (for the held-nRST case) | remote | proven | `docs/experiments/2026-10-19-mspm0c1104-lockout-root-cause.md`, 2026-10-19 |

**State: debug port answers, core never examined**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| DSSM factory reset (0x020A): the command TI documents for this chip, erases main flash and resets NONMAIN; the core may still need the wait-for-debug hold afterwards (second lockout: the ROM answered (RCR 0x0A, RDR 0x00010003), the loop stopped, main flash read all 0xFF and NONMAIN TI's default; then write oob-flash.bin and start with an nRST board reset. Erases main flash; back it up first) | remote | proven | `mspm0c1104/bench/lockout_diag.tcl`, 2026-10-24 |

Do not: DSSM mass erase (0x020C) (the C1104 does not answer it; CCStudio's GEL says mass erase is not available; `mspm0c1104/FAQ.md`, 2026-10-15).

<details>
<summary>Also tried, did not work (5)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| bench/recover_halt.tcl, about 7 variants and 72 halt-and-program retries (second lockout: DHCSR stays 0, the core never halts) | remote | failed | `mspm0c1104/FAQ.md`, 2026-10-24 |
| Unplug USB for 5 s, replug, run recover_halt.tcl again (one try) (second lockout) | hands | failed | `mspm0c1104/AGENTS.md`, 2026-10-24 |
| uhubctl power cycle of the probe's hub port, 30 s, four times (second lockout; the probe re-enumerated each time, whether VBUS dropped is unknown) | remote | failed | 2026-10-24 |
| DSSM wait-for-debug (0x0206) through the SEC-AP mailbox, then nRST (bench/lockout_diag.tcl c1104_wfd) (second lockout: the ROM answers (RDR 0x00010003) but the loop continues; CPUID reads 0) | remote | failed | `mspm0c1104/bench/lockout_diag.tcl`, 2026-10-24 |
| Power-AP hold as OpenOCD's ti_mspm0.cfg does it (DPREC 0x104008, SPREC 1), 400 writes (second lockout: DPREC reads back its reset value) | remote | failed | 2026-10-24 |

</details>

**State: probe in its update loader**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| xdsdfu -I 00000000 -f firmware_3.0.0.43.bin -s <probe serial> -r puts the probe back in runtime mode; with more than one probe plugged in, never run xdsdfu -m without -I <serial> (enumerates again under its own serial on firmware 3.0.0.43) | remote | proven | `cc35x1/build/zephyr-ti-fork/flash-2026-12-13/RESULT.md`, `docs/frl.md`, 2026-12-14 |

USB hub ports recorded for this board:

- The probe's hub port power cut not checked, 2026-10-24. Four 30 s cycles; the probe re-enumerated each time, whether VBUS dropped was not measured.

Restore: xPack OpenOCD (flash write_image erase, verify_image); back up before every ported example. Regions: main flash (oob-flash.bin); NONMAIN is left as is (factory reset policy only, Type B).

<!-- recovery:end -->
