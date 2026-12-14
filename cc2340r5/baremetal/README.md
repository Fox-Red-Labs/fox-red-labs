# How fast is the TI LP-EM-CC2340R5 (CC2340R52) on bare metal with TI Arm Clang?

Terms: CoreMark, SysTick, NVIC, VIMS and CCFG are defined below and in [docs/vocab.md](../../docs/vocab.md). Errors and fixes: [FAQ.md](../FAQ.md).

EEMBC CoreMark scores 111.09 at -O3 (2.31 per MHz at 48 MHz) and 57.54 at -Oz, with TI Arm Clang 5.1.1 and no operating system, measured on the board on 2026-10-05. That is 94% of Arm's published figure for the Cortex-M0+ core, with flash wait states in the path. Interrupt latency from pend to handler is 28 to 29 CPU cycles (about 0.6 microseconds at 48 MHz, including one timer read), and one write to the GPIO toggle register takes 2 cycles.

Built and flashed from an Intel Mac (macOS 15.7.9; Apple Silicon: see [FAQ.md](../FAQ.md#does-this-work-on-an-apple-silicon-mac-windows-or-linux)) with SimpleLink Low Power F3 SDK 9.21.00.36, SysConfig 1.26.3 and UniFlash 9.6.0. The board carries the CC2340R52 chip, 36 kB of RAM; the CC2340R53 is a 64 kB version on a separate board, LP-EM-CC2340R53, and was not tested. 1 kB = 1,024 bytes.

Contents: [results](#results-measured-2026-10-05), [run it](#run-it), [recipe](#recipe), [what it measures](#what-it-measures), [memory](#memory-from-the-linker-map-memory-configuration), [what to do next](#what-to-do-next), [files](#files).

## Results, measured 2026-10-05

CoreMark is EEMBC's standard benchmark for small processors: higher is faster, and "per MHz" divides out the clock so chips at different speeds compare.

| LP-EM-CC2340R5, 48 MHz, TI Arm Clang 5.1.1, bare metal | -O3 | -Oz |
|---|--:|--:|
| CoreMark, iterations per second | **111.09** | 57.54 |
| CoreMark per MHz | **2.31** | 1.20 |
| One write to the GPIO toggle register (16 back-to-back writes), cycles | 2.0 | 2.25 |
| GPIO toggle register write in a loop, cycles per pass, loop included | 2.1 | 9.0 |
| Empty loop, cycles per pass | 1.05 | 7.0 |
| GPIO toggle through TI's driver call `GPIO_toggle`, cycles per pass, loop included | 19.2 | 31.0 |
| Interrupt latency, pend to handler, direct vector, cycles (includes one SysTick read) | 29 | 28 |
| Flash used (measured build) | 36.8 kB | 25.6 kB |

Use -O3 for speed: -Oz halves CoreMark here and saves 11 kB of flash. The loop rows include the loop itself, so -Oz's 9.0 is mostly its slower loop (7.0), and 9.0 minus 7.0 gives the 2 cycles of one write. At -O3 the same subtraction gives 1.05, less than the 2.0 measured with 16 writes in a row. **Unknown (suspected: the -O3 loop's branch overlaps the write in the pipeline; not checked).** Trust the 16-write row for the cost of one write. A write every 2 cycles does not mean the pin toggles at 24 MHz; the pin's own speed was not measured. The interrupt latency counts one read of SysTick (the Arm core's 24-bit timer, here counting every CPU cycle) inside the handler, and that read is cheaper at -Oz (two back-to-back reads are 5 cycles apart at -O3, 2 at -Oz), so 29 against 28 is not a real difference between the builds.

Each build ran once; the loop rows are the best of 5 passes within that run. Both runs pass CoreMark's own check ("Correct operation validated", crcfinal 0x4983). Clock read back as 48 MHz (`ClockP_getCpuFreq`); a short host-timed check of the cycle counter gave 48.02 and 48.07 MHz, which agrees but over only 0.3 s. Flash wait states read live from the chip: 2 (1T) and 2 (2T), the factory-trimmed values. The flash cache and prefetch unit (VIMS) had cache, prefetch and micropredictor on (`CCHCTRL` 0x7). Interrupt latency was the same on all 200 tries in each build.

How it compares:

- **Against Arm's figure.** Arm's published CoreMark for the Cortex-M0+ is 2.46 per MHz (Arm Application Note 350, CoreMark on Cortex processors). 2.31 is 94% of it, with flash wait states in the path.
- **Against the MSPM0G3507**, same core, same compiler: 2.46 per MHz at 32 MHz and 2.30 at 80 MHz (rows `coremark_per_mhz` in `data/results/mspm0g3507.csv`). The two chips land within 1% of each other per MHz at full speed.
- **Against Zephyr with GCC on this same chip** (`coremark` rows in `data/results/cc2340r5.csv`): four Zephyr builds scored 58.42 (-Os), 74.13 (-O2), 79.54 (true -O3) and 84.07 (-O2 with loop unrolling, the build Zephyr's benchmark names O3). Against the best of them, 111.09 here is 32% more. That comparison changes the compiler and the operating system at once, and Zephyr's timer setup on this chip as well, so the 32% is not the compiler alone.

The CoreMark scores, the GPIO rows and the interrupt latency are rows in `data/results/cc2340r5.csv` (one `irq_latency` row holds both builds, 28 to 29). The flash and RAM sizes come from the linker maps in the build folders and have no row.

## Run it

You need the SimpleLink Low Power F3 SDK, SysConfig, TI Arm Clang (it comes with CCStudio) and UniFlash; the downloads are in [What you need before you start](../README.md#what-you-need-before-you-start). `run.sh` finds them in `/Applications/ti` or `~/ti` the way the repo's `frl` tool does; if one is elsewhere, set `FRL_F3_SDK`, `FRL_SYSCONFIG`, `FRL_TICLANG` or `FRL_DSLITE_SH` to it. A missing tool stops the script with its download page, for example `Not installed: UniFlash (its dslite.sh flashes the board)`.

Run from this folder. `--build-only` touches no hardware.

```bash
./run.sh O3 --build-only
```

```bash
./run.sh Oz --build-only
```

The last two also flash and capture, so first tell them your board. The connection file `../CC2340R5.ccxml` (an XML file that tells UniFlash which probe and chip to use) holds another board's probe serial in two places: the `SEPK.POD_SERIAL` value and the "Enter the serial number" value. Replace both with yours (`xdsdfu -e` lists them). Find the board's serial port with `ls /dev/cu.usbmodem*` (the board's UART is the name ending in `1`) and pass it, since the script's default port is that other board's:

```bash
SERIAL_DEV=/dev/cu.usbmodem<probe serial>1 ./run.sh O3
```

```bash
SERIAL_DEV=/dev/cu.usbmodem<probe serial>1 ./run.sh Oz
```

The build-only runs build and check the CCFG (the chip's boot configuration). The flash runs also open the serial port at 115200, flash with UniFlash's command-line loader (`dslite.sh --mode flash -c ../CC2340R5.ccxml -e -f -u build-<variant>/bench.hex`), and save the output to `results/run-<variant>.txt` (a folder the script makes). `run.sh` finds the connection file from the repo's own location, so no path in the script needs editing. `-e` prints progress messages; it is `--verbose`, not erase. Capture stops at `BENCH DONE` or after 300 seconds. The script also saves the host time for every line, for the clock check below.

The script refuses to flash unless the generated `ti_devices_config.c` has `allowDebugPort`, `allowChipErase`, `allowFlashProgram` and `allowReturnToFactory` all `CCFG_PERMISSION_ALLOW`, so an image cannot lock the debug port. What each stop message means is in [FAQ.md](../FAQ.md#runsh-in-baremetal-stops-what-each-message-means).

If a saved capture shows the wrong optimization, check that it contains this build's own `I,optimization` line before `BENCH DONE`. **Our mistake:** the old program repeats its report every 10 seconds, and the first -Oz capture saved the previous program's report. `run.sh` now waits for a `BENCH DONE` that follows this build's `I,optimization` line.

## Recipe

| Item | Value |
|---|---|
| Board | LP-EM-CC2340R5 (CC2340R52: Arm Cortex-M0+, 512 kB flash, 36 kB RAM), XDS110 probe. Board revision: not recorded |
| SDK | SimpleLink Low Power F3 SDK 9.21.00.36 LTS, NoRTOS (TI's no-operating-system driver layer) |
| Starting point | `examples/nortos/LP_EM_CC2340R5/drivers/empty` (ticlang makefile and linker file) |
| SysConfig | 1.26.3 CLI |
| Compiler | TI Arm Clang 5.1.1.LTS (from CCStudio 21.0.1); the program reports it as `TI Arm Clang TI Clang 22.1.6`, the LLVM version underneath |
| Flags | `-O3` or `-Oz`, plus `-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -gdwarf-3` and the SysConfig `.opt` file, as in the SDK makefile |
| CoreMark | EEMBC sources unmodified (commit 1f483d5, SHA-1 in `coremark/coremark-source.sha1`), new `core_portme.c/.h`. `PERFORMANCE_RUN` (seeds 0, 0, 0x66), `MEM_STACK`, 2k iterations |
| Code location | Flash. No `.TI.ramfunc` section in either map |
| CPU clock | 48 MHz, SysConfig default. `ClockP_CPU_FREQ` is 48000000 for CC23X0 in `kernel/nortos/dpl/ClockPLPF3.h`, printed at run time from `ClockP_getCpuFreq()` |
| Flash wait states | Not set by this program. `hw_fcfg.h` says the factory trim is "Flash 1T wait states (default: 2 WS trimmed)" and "Flash 2T wait states (default: 5 WS untrimmed, 2 WS trimmed)". The program prints the live `VIMS.FLWS1T`, `VIMS.FLWS2T` and the factory trim values (`I,vims_flws1t`, `I,fcfg_flws1t` and so on) |
| Cache | VIMS has a cache, prefetch and micropredictor (`VIMS.CCHCTRL`, `hw_vims.h`). Not set by this program; the live register is printed as `I,vims_cchctrl` |
| CCFG | SysConfig default, byte-identical to the stock `empty` example's generated `ti_devices_config.c` (diffed 2026-10-05) |
| Power | `PowerLPF3_DISALLOW_STANDBY` and `PowerLPF3_DISALLOW_IDLE` constraints set, so the CPU never sleeps and SysTick counts every cycle |
| Supply | USB, through the LaunchPad. Not measured |
| Timer | SysTick on the CPU clock, 24-bit, with a wrap counter: one tick is one CPU cycle (`bench_timer.h`) |
| Date | Built 2026-10-05 |

Changes from the SDK `empty` example, all of them:

1. `bench.syscfg` is `empty.syscfg` plus the four UART2 lines copied from the SDK's `uart2echo.syscfg` (XDS110 backchannel UART).
2. `lpf3_nortos.cmd`: stack 1 kB raised to 4 kB, because CoreMark keeps its 2 kB work area on the stack. Heap stays at the SDK's 8 kB.
3. `makefile`: more source files, `OPT` instead of the fixed `-Oz`, runs from `build-<variant>/`, and `-Wl,--search_path=.` so the linker file finds the generated `.genmap`.
4. `bench.c` replaces `empty.c`. `main_nortos.c` is the SDK's, unchanged.

The same program and method run on the MSPM0G3507 in mspm0g3507/mcu-bench/baremetal/, which is why the two chips compare per MHz.

## What it measures

Loops timed by the SysTick cycle counter, best of 5 passes.

| Row | What |
|---|---|
| `timer_read` | one `bench_cycles()` call (27.6 cycles at -O3, 64.05 at -Oz); the timing overhead, not a chip figure, so not in the results table |
| `empty_loop` | loop overhead |
| `gpio_toggle_driver` | `GPIO_toggle(CONFIG_GPIO_LED_0)`, the TI driver call |
| `gpio_toggle_register` | direct write to `GPIO.DOUTTGL31_0` in a loop |
| `gpio_toggle_str16` | one write to `DOUTTGL31_0`: 16 back-to-back store instructions in inline assembly, minus a SysTick read pair |
| `systick_read_pair` | two back-to-back SysTick reads |
| `irq_latency_best`, `_worst_of_200` | pend a spare radio-block interrupt line, LRFD IRQ0 (IRQ 6, the line the Zephyr CoreMark build used) through the NVIC (the Arm core's interrupt controller), read SysTick as the handler's first line. Direct vector, installed with `HwiP_plug`, no wrapper |

The LED used is the SDK's `LED0`, DIO14 (red). The Zephyr build toggled DIO15 (green). Same register either way.

Output on the XDS110 UART at 115200, in the shared benchmark program's format: `BENCH START`, `I,key,value` lines, `R,name,cycles,iterations,description` lines, CoreMark's own report (including `crclist`, `crcmatrix`, `crcstate`, `crcfinal` and "Correct operation validated"), then `BENCH DONE`. The whole report repeats every 10 seconds, with `I,pass,<n>`.

Clock check: `I,cycles_now` is printed at the start and end of each report. Cycles between two passes divided by the host seconds between those lines gives the real CPU clock.

## Memory, from the linker map MEMORY CONFIGURATION

| Build | Flash used, of 512 kB | SRAM used, of 36 kB | CCFG |
|---|--:|--:|--:|
| -O3 | 36.8 kB (0x9318) in the measured build; 36.6 kB (0x9244) after the rebuild that removed the compiler's version string | 15.8 kB (0x3F02) | 2 kB |
| -Oz | 25.6 kB (0x6692) in the measured build; 25.4 kB (0x65BE) after the rebuild | 15.8 kB (0x3F02) | 2 kB |

On the LP-EM-CC2340R5 the 15.8 kB of SRAM used, of 36 kB, includes the 8 kB heap and the 4 kB stack, reserved by the linker file whether or not they are used. The figures are for the whole program.

## What to do next

- Energy per CoreMark iteration and sleep current need a power meter. **Tool or docs:** the LP-XDS110ET probe's EnergyTrace has no Mac support.

## Files

| File | From |
|---|---|
| `bench.c`, `bench_timer.h`, `coremark/core_portme.c`, `coremark/core_portme.h` | written here |
| `main_nortos.c` | SDK `empty` example, unchanged |
| `bench.syscfg`, `lpf3_nortos.cmd`, `makefile` | SDK `empty` example, changed as listed above |
| `coremark/core_*.c`, `coremark/coremark.h`, `LICENSE.md` | EEMBC, unmodified |
| `run.sh` | build, check, flash, capture |
