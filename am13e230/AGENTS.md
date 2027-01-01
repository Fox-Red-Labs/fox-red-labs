# TI LP-AM13E230 LaunchPad development kit: notes for an AI coding assistant

That the board ships with empty flash (only the power LEDs light until you load a program), that a hand-written connection file can fail with SWD error -615 on every try, and that TI's fastrts math example faults unless the TMU is switched on before `main()`. This file is the short list, each item comes from runs on one board unless it says otherwise.

Errors and fixes: the [LP-AM13E230 FAQ](FAQ.md) in the Fox Red Labs repo. Terms: the **TMU** is a trig math unit (sine, cosine, divide in a few clock cycles); the **NPU** is a neural-network accelerator; **FOC** (field-oriented control) is the math a motor drive runs every PWM period; **DSLite** is the command-line flasher inside CCStudio; **NONMAIN** is the chip's boot configuration area; **CoreMark** is a standard CPU speed test. 1 kB = 1,024 bytes. Checked 2026-10-08 to 2026-10-10 on an Intel Mac, macOS 15.7.9, with AM13E2x SDK 26.01.00.03.STS, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, UniFlash 9.6.0, CCStudio 21.0.1 and probe firmware 3.0.0.41, on one Rev E2 LP-AM13E230 (prototype XAM13E23019 silicon).

**How to use it.** Copy this file into the top folder of your own project as `AGENTS.md`. Most coding assistants read that name; for one that reads `CLAUDE.md`, copy it under that name or add the line `@AGENTS.md` to your `CLAUDE.md`. Paths below in backticks starting `am13e230/` are in the Fox Red Labs repo, where the evidence for each line lives; they are not in your copy, and links in this file only work inside that repo.

## The board

| Part | Fact |
|---|---|
| Chip | AM13E23019: Arm Cortex-M33 at 200 MHz with FPU, a TMU reached as custom instructions, and a TinyEngine NPU; 512 kB flash, 128 kB RAM (`am13e230/README.md`) |
| Peripherals | Five motor PWM modules, three 12-bit ADCs at 7.81 million samples a second, programmable-gain amplifiers, fast comparators (`am13e230/README.md`) |
| Board | Isolated debug probe, CAN-FD transceiver, 5 V encoder header, red and green LEDs, wake and bootloader buttons, power header J10, 40-pin BoosterPack headers. No motor driver (`am13e230/README.md`) |
| Revision | Read the back: `MCU178E2` is E2 (what was run); `MCU178E1` has different pins (user guide SLVUDH9, section 3.1) |
| LED | LED4 red on PA5 (`am13e230/README.md`) |
| Serial | Backchannel UART at 115200 on `/dev/cu.usbmodem<serial>1` (`am13e230/README.md`) |
| MCPWM4 outputs | All on header J4: 1A pin 40 (PB3), 1B pin 39 (PA7), 2A pin 38 (PB1), 2B pin 37 (PA2), 3A pin 36 (PB2), 3B pin 35 (PA25); 1B, 2A and 3B are routed differently on E1 (`am13e230/FAQ.md`) |

## Start here

Built with CCStudio 21.0.1 (TI Arm Clang 5.1.1.LTS, DSLite), SysConfig 1.28.0, the AM13E2x SDK 26.01.00.03.STS in `/Applications/ti/am13e230x_sdk_26_01_00_03` and UniFlash 9.6.0; probe firmware 3.0.0.41. Check the revision on the back first: `MCU178E2` is what was run. The probe serial `<serial>` comes from `xdsdfu -e` (in CCStudio's `ccs_base/common/uscif/xds110/` folder).

| Step | Command |
|---|---|
| Identify (read-only; writes the connection file) | `am13e230/tools/identify.sh <serial>` |
| Backup | `python3 tools/frl/frl.py backup --board am13e230 --probe <serial>` reads each region twice and compares. The regions: main flash 0x00000000, 0x20000 words (512 kB); NONMAIN 0x60100000, 8 kB, read only and never written back. By hand: `DSLite memory -c <ccxml> -r <addr>,<words> -o <file>`. The board shipped blank, so there is no factory image to keep (`am13e230/FAQ.md`) |
| Build and flash the blink (period in ms) | `am13e230/blink.sh 250 <serial>` |
| Check | `am13e230/tools/led_check.sh <serial>` reads PA5 (LED4, red) six times; changing values mean a blink |
| Start a flashed image reliably | `DSLite flash -c <ccxml> -e -f -v -r 1 -u -t 60 <image>.out` |
| Restore | `python3 tools/frl/frl.py restore <backup folder> --probe <serial>`. The shipped flash was blank, so a restore here puts back a blank chip; TI's `gpio_toggle_output` was left running |

`blink.sh` runs SysConfig, compiles with `tiarmclang -O2 -mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mfpu=fpv5-sp-d16 -mfloat-abi=hard`, links against the SDK's prebuilt libraries and flashes with DSLite. Box to changed blink took 22 s from the command line (build 2.7 s, flash 3.3 s) and 60 s through CCStudio (`data/results/am13e230.csv`, `time_to_blink`). The SDK's own `make` needs `CCS_PATH=/Applications/ti/ccs2101/ccs` and `SYSCFG_PATH=/Applications/ti/sysconfig_1.28.0`, plus CMake and Ninja (used here: CMake 4.4.4 and Ninja from a pip venv).

## If you see this

| What you see | Cause | Do this | Check |
|---|---|---|---|
| `xds110reset` runs without an error and the program keeps running; a reset step in a recovery never helps | On this LaunchPad revision the probe's reset line is not wired to the chip's NRST pin. TI confirms it and plans the fix for board revision B (E2E thread 1703670) | Do not count on the probe's reset. Fit a jumper wire from J12's reset pin to J2 pin 16, or restart with the S1 button, a software reset or a USB replug | The console counter ran straight through `xds110reset -a toggle` (`ports/nanomodbus-am13/logs/probe-reset-test.txt`, 2026-12-13). Not checked with the jumper fitted |
| An image that enters STANDBY never wakes: the watchdog does not reset it, the debugger cannot connect, the reset pin does nothing | TI's errata sheet SLAZ778A, LFOSC_ERR_01 (silicon revision 0 only): the low-frequency oscillator does not start in STANDBY, so nothing clocked by it can wake the chip. RST_ERR_01 (revisions 0 and A): an NRST pulse shorter than 1 ms can hang the chip until a power cycle | Read the errata sheet before any low-power or reset work. Keep NRST low longer than 1 ms; more than 1 s is a power-on reset (TI SDAA226). Recover with S5 held and a tap of S1, then reflash | Matches the lockout of 2026-10-21 (`ports/msp430-to-mspm0/lpm3-wake/PORT.md`). The silicon revision of the lab's board is not known: the DEVICEID field is not programmed on these parts (E2E thread 1698153), so it has to be read from the package marking |
| A flash write passes verify (an on-chip check and a read-back) on the MSPM33 or AM13, but the new program never starts: the LED does not change, or the old program still runs | A program that switched the flash caches on (TI's examples do at 160 MHz) leaves old flash lines in them. The debugger reads flash past the caches, so verify passes, and the reset then fetches the old vector table from the cache. Seen 2026-10-22: PC inside the previous image after a correct write | Clear `FRI FRD_INTF_CTRL` (0x4002900C: bit 1 data cache, bit 2 code cache; same address on both chips) while the core is halted, write, then reset. The Digital Lab does it | The LED toggles at the image's rate after the reset |
| MSPM33 or AM13 does not answer the debugger after an interrupted write or an erased vector table, and a reset or replug does not clear it | The boot code faults before the debugger can stop the core (CFG-AP `BOOTDIAG` reads 0x08000007) | Wait-for-debug with the register sequence CCStudio's debug server writes, taken from its own log: ten times (SPREC bit 0, DPREC0 bit 14, SPREC bit 0) at AP 4, then DPREC0 0x002C4027, 0x000C6027, 0x000C602F, DHCSR halt requests with DEMCR VC_CORERESET set, DPREC0 0x000C202F, 0x0048202F, 0x0008602F, 0x00120008. The GEL file's shorter hold-then-0x00120008 is not enough on a chip that faults at boot. The Digital Lab connects this way first; nothing is written and no mass erase is needed | The core halts at its first instruction and flash reads back |
| `Failed: Target is not halted` at the end of a DSLite flash, after `Program verification successful` | DSLite tries a step after the program already started running | Nothing: the image is written and verified | A pin read or 10 ms sampling of PA5 shows the new timing |
| `error -614` on every read (CCStudio) | `restart` was sent while the target was running; the debug port stops answering | Unplug and replug USB. Next time read the state, `pause` if it says Running, then `restart`, then `continue` | A read works |
| Usage fault, `CFSR 0x80000`, in `mathlib/fastrts` | The compiler moves TMU instructions above `Device_Init()` while the TMU is off | Define `int _system_pre_init(void)` that does `SCB->CPACR \|= (3UL << 0); __DSB(); __ISB(); return 1;`. A line at the top of `main()` does not help | CFSR and HFSR read 0 |
| `'__device_dts_ord_DT_N_ALIAS_led0_P_gpios_IDX_0_PH_ORD' undeclared here` (`west build -b lp_am13e230 samples/basic/blinky`) | Zephyr's board has no LED, GPIO or serial driver; the 4.4.2 release has no `lp_am13e230` board | Use `am13e230/zephyr/led-proof` or TI's SDK example | The LED toggles |
| `GCONV layer NOT offloaded to TI-NPU` (NNC log) | The layer runs on the CPU, so the 30k model gains only 2.4 times | Expected; do not chase it | Speed-up near 2.4 on the 30k model |
| Instruction bus error, `CFSR 0x100`, on the `type=m33cde` NNC build | NNC 2.1.2's code does not compile cleanly with TI Arm Clang 5.1.1; turning the error into a warning builds a program that faults | Use the NPU build or plain C | The model gives its 20 of 20 answers |
| After flashing the Zephyr `hello_world` built with the open UART pull request 110526, the console is silent and DSLite and `frl identify` fail with Error -615 (no SWD header) | Not traced; the image may sleep or fault so the debug port goes away | Do not run the Zephyr image on this board without the recovery in hand: hold S5, tap S1, release S5, then restore (`portability/zephyr-drivers/m33/README.md`, 2026-11-13) | The debugger attaches again |
| A bench test flashed with `runtest.sh` or `flashrun.sh` reads all-zero result words after the first reset, and a second reset runs it | Not found: 28 of 28 flash-then-first-reset runs started the program (VTOR_NS 0, vector table offset 0, reset cause 0x1D, no halt or reset-catch bit stuck, flash caches on). RAM keeps its words through a CPU reset, so results from an earlier run can also pass as new ones | `runtest.sh` zeroes the 32 result words before the reset, checks word 0 for the 0xD0DE tag, and if it is missing writes `<log>.diag` (VTOR_NS, SCB VTOR, reset cause, DHCSR, DEMCR, PC) and resets once more; two failures exit 6. Read the `.diag` first | `am13e230/stm32g4-hal/compat/logs/board-2026-12-08-fix/` (every `-postfix` run started on the first reset) |
| `HAL_DMA_Init` returns `HAL_ERROR` with `ErrorCode` 0x100 for an ST `DMA_REQUEST_*` name (companion build) | The chip has no DMA trigger for that peripheral (a DAC, a SAI, a timer request). Names it has map to its triggers: USART and LPUART to UC4, SPI1 to SPI4 to UC0 to UC3, I2C1 to UC2, ADC1 to ADC0, MEM2MEM to 0 | Use a memory-to-memory transfer or the interrupt form; a number up to 64 is taken as the chip's own trigger | `am13e230/stm32g4-hal/compat/logs/board-2026-12-08-fix/t_dma_req-postfix-run1.txt` (words 7 to 9) |
| A 30 s ST timeout on a UART, SPI, I2C or ADC call returns `HAL_TIMEOUT` after 21 s (200 MHz) or 17 s (250 MHz) | The SDK counts CPU cycles in 32 bits. The companion cuts a longer finite timeout to the longest finite wait; `HAL_MAX_DELAY` stays forever | For a longer wait, loop over a call with a shorter timeout | `am13e230/stm32g4-hal/compat/logs/board-2026-12-08-fix/t_args-postfix-run1.txt` (words 12 to 14) |
| `frl identify` answers but every attach fails (FRL-E006, "Examination failed"); AP0 does not answer; the power port's DPREC0 toggles 0x00600003 and 0x00620003 | GSC VTOR_NS (0x40047B84) holds 0x20000000 (empty SRAM), so each reset fetches stack pointer 0 and program counter 0 and locks up (reset cause 0x15). It survives a system reset, a boot reset, a software power-on reset and the hub-port cut; a USB unplug clears it. Seen after a DSLite write with `-r 1 -u` | `bash tools/recovery/am13_vtor_fix.sh <probe serial> <log folder>`: wait-for-debug hold, write 0 to 0x40047B84, debug system reset. No flash write, no erase. Never stop a script while it writes flash | Reset cause 0x1A and a plain attach 3 of 3 (`am13e230/bench/logs/recovery-2026-12-08/README.md`, logs 08 and 09) |
| A verified DSLite write (`-f -v -u`, no reset) leaves the console silent; the same image runs when flashed with `-r 1` | The new image ran on the old program's cached flash lines: HardFault at start-up | Add `-r 1` (`"reset": 1` in the bench's `boards.json`), or switch the caches off over SWD first | From another program: silent 4 of 4 and 3 of 3; with `-r 1` 3 of 3 answered; whole set 4 of 4, three times (`am13e230/bench/reset-on-write-2026-12-31/how.md`) |

Traps shared with other boards: TRAPS.md.

## Traps

1. **A new board does nothing.** Flash is blank (all 512 kB read 0xFF, twice); only the power LEDs light and the UART is silent until you load a program (`am13e230/FAQ.md`).
2. **DSLite memory reads can leave the core halted.** A polling loop on a result word can end the run. Flash with a system reset, wait, then read once (`am13e230/tools/run_image.py`) (`am13e230/FAQ.md`).
3. **A connection file you write fails with -615.** Use `am13e230/AM13E23019_<probe serial>.ccxml` with your serial, or set the property `SWD.SWJ_DP_DEFAULT_MODE` to 0.
4. **TI's CoreMark example prints nothing.** Send `printf` to a RAM buffer (a 15-line `ee_printf` replacement, built with `-fno-builtin-printf` and 9k iterations) and read `cm_log:2048` (`am13e230/FAQ.md`).
5. **CoreMark drops about 30% from -O3 to -O2.** Expected: 872.4, 612.7, 477.1 and 438.1 per second at -O3, -O2, -Os, -Oz. Quote the flag (`am13e230/RESULTS-am13e230.md`).
6. **`west flash` needs OpenOCD built from source** (3.5 minutes; `brew install autoconf automake` first); Zephyr's SDK and xPack builds lack the flash driver (`am13e230/FAQ.md`).
7. **NNC has no Intel Mac build.** It was run on GitHub's Linux machines (`am13e230/RESULTS-am13e230.md`).
8. **The stepper:** the kit's 28BYJ-48 on its ULN2003 board runs from J4 pins 40, 38, 36 and 34, 5 V from J3 pin 21, ground from J3 pin 22. If it buzzes without turning, two signal wires are swapped (`am13e230/FAQ.md`).
9. **A deep-sleep image with no GPIO wake source can lock the debugger out.** An MSP430 port in STANDBY0 with only the watchdog interval timer as wake source never woke, and every connect then failed (DSLite -613, -6310, -6311). The SDK names the wake sources: a GPIO for STANDBY, the watchdog for STOP. Keep a button wake and a 5 s awake window at boot in any sleep image. DSLite's `-e` means verbose output, not erase (`ports/msp430-to-mspm0/README.md`, trap 3 and 8). Recovery steps: `docs/remote-board-recovery.md`.
10. **A stopped write can leave a boot loop.** Never stop a script while it writes flash. If the board then fails every attach while `frl identify` still answers, check GSC VTOR_NS (0x40047B84) first; see the row above (`am13e230/bench/logs/recovery-2026-12-08/README.md`).
11. **Both general-purpose timers run at half the CPU clock, and none has a PWM profile.** TIMG12 (32 bits) counted 100 MHz at a 200 MHz CPU and 125 MHz at 250 MHz; TIMG4 (16 bits, with a prescaler) also read 100 MHz at 200 MHz. SysConfig's timer module offers only periodic and one-shot profiles; PWM comes from the five MCPWM modules (`am13e230/bench/logs/st-2026-12-08/t_delay-200mhz-run1.txt`, `t_tim-final-run1.txt`).
12. **The chip runs at 250 MHz from the 25 MHz crystal.** SysConfig `sysctl.SYSPLL_Qdiv = 40` gives CPUCLK 250 MHz (32 gives 200 MHz); an image built with it ran with SDK 26.01.00.03's start-up code and no flash wait-state change, 1000 ms of `HAL_Delay` measured 1000.0008 ms on a timer (`am13e230/bench/logs/st-2026-12-08/t_delay-250mhz-run1.txt`). The crystal is 25 MHz on a Rev E2 board: with the CPU clocked straight from it and no PLL, the cycle counter read 25.0003 to 25.0006 MHz against the host clock in 3 runs of 30 s (`am13e230/bench/hfxt/hfxt.log`). The Rev A schematic (SLVMFF5, revision history) changes the crystal to 20 MHz, and no Rev A board was checked: read the revision on the board before setting the crystal frequency.
13. **Check an ADC input with no wire.** ADC0 input 15 is PA16. DriverLib lists no internal ADC channel, but a pad the chip drives as a GPIO output reads 4095 high and 0 to 4 low on the ADC at the same time (internal 3.3 V reference), 3 of 3 runs (`am13e230/bench/logs/st-2026-12-08/t_adc-run1.txt`).
14. **Read a PWM pad with the debugger only after switching its input on.** MCPWM4 output 1A is PB3, which is port B bit 3 (`GPIO1`, DIN31_0 at 0x400F3380); an output-only pad reads 0 until `DL_GPIO_setInputEnableBit` is set. The time base period register is 16 bits and holds the count minus 1, so a 50 ms period at 200 MHz needs clock divider 256 (period register 39061) (`am13e230/bench/logs/st-2026-12-08/t_pwm-ph1-run1.txt`).
15. **Test a pin interrupt with no hands.** Writing the pin to the GPIO interrupt-set register (`DL_GPIO_setInterrupt`) raises it in software, and a pad the chip drives while its input path is on gives real edges: 5 of 5 and 10 of 10 reached the handler (`am13e230/bench/logs/st-2026-12-08/t_exti-final-run1.txt`).
16. **An OpenOCD write can stop at the first erase and pass on the second try.** `frl flash` ended with `Timeout waiting for flash command completion` on 2026-12-08 and passed on the next call; the chip still booted.
17. **One UNICOMM instance is a controller or a target, never both.** `DL_I2CC_enablePower` and `DL_I2CT_enablePower` each set the instance's protocol mode, so the second call leaves the first block's registers reading 0; a controller that addresses its own target on the same instance cannot be built, and two instances need a wire between their pads (UC2 SDA PA22 and SCL PA23; UC4 is the backchannel UART). The SDK's `DL_I2CC_flushTXFIFO` waits forever on a block that is not running (`am13e230/bench/logs/st-2026-12-08/board-notes-2026-12-08.txt`, item 1).
18. **`HAL_DMA_Init` stops in `__error__` with ST's request names.** TI's layer asserts `Init.Request <= 64` (the chip's trigger numbers) and ST's `DMA_REQUEST_*` names are larger numbers. Pass 0 and set the UART's or SPI's own trigger when the transfer starts (`board-notes-2026-12-08.txt`, item 2; the same program ran in `am13e230/bench/logs/st-2026-12-08/t_spi_dma-run1.txt`).
19. **A UART receive DMA never shows the receive timeout.** With the FIFO threshold at one entry the DMA empties the FIFO at once and the timeout interrupt is not raised (counter 0 in a run that received 64 bytes). Idle-line detection from the DMA's remaining count over two quiet 1 ms ticks gave the expected receive events (`board-notes-2026-12-08.txt`, item 3; `am13e230/bench/logs/st-2026-12-08/t_uart_dma-run1`).
20. **A NACK on a transfer without STOP raises no NACK interrupt.** The controller status reads idle with the error flag set (0x00040826) and the raw interrupt status 0, and the bus-busy flag can stay set; a driver that waits only for the interrupt times out. Take the error flag as the NACK and clear a stale one before the next transfer (`board-notes-2026-12-08.txt`, item 4; `am13e230/bench/logs/st-2026-12-08/t_i2c-nack-run1.txt`).
21. **ChibiOS needs a stub `main()` that loads PSP and sets CONTROL.** The SDK start-up enters on the main stack; the ARMv8-M-ML kernel port itself runs unchanged (`ports/chibios-am13/board/main_rt.c`, `ports/chibios-am13/logs/rt3.txt`).
22. **After a GPIO write a pad reads its new level up to 29 core cycles later.** Wait before reading it back (`ports/chibios-am13/logs/hal3.txt`).
23. **The pack lists neither region of 0x60100000 to 0x6011FFFF.** The AM13E230x TRM (SPRUJF2B Table 13-3) puts a read-only FACTORY region at 0x60110000 and DATA at 0x60118000 (Figure 13-2 draws FACTORY at 0x60118000). Never write 0x60100000 to 0x6011FFFF (`ports/probe-rs-targets-ti/logs/trm-extracts.txt`).
24. **A stack overflow is silent unless you set the limit.** Write the lowest address of the stack to MSPLIM first in `main` (the lines are under "Use it" in `ports/crashdump-mspm0/CORTEX-M33.md`); the crash-dump kit then names the function that overflowed, 9 of 9 here (`ports/crashdump-mspm0/logs/m33/board-am13e230-O1.txt`).

## What fits

TI's SDK builds 100 of 100 LaunchPad examples; 80 were flashed and run for 4 s, 79 clean (no fault registers set), the failure being `mathlib/fastrts` (the usage fault in the table above). Clean does not mean the example did its job (`examples_built` and `examples_ran_clean` in `data/results/am13e230.csv`). All four room-occupancy models fit; the 30k model's plain-C code is 18.7 ms.

## What ran here

- CoreMark -O3: 872.4 per second at 200 MHz (4.36 per MHz), data sheet 870; TI's own files 871.6 (`am13e230/RESULTS-am13e230.md`).
- One FOC step: 117 cycles with the TMU (0.585 µs), 655.6 with the C library. sinf plus cosf: 11.6 cycles with the TMU, 512.7 without (`am13e230/RESULTS-am13e230.md`).
- Occupancy models plain C -O3: 0.489, 1.250, 5.055, 18.71 ms, 20 of 20 vectors. On the NPU 0.107, 0.205, 0.630, 9.535 ms (4.7 to 8.8 times faster than TI's CPU build, 2.4 on the largest) (`am13e230/RESULTS-am13e230.md`).
- UART loop clean up to 6.25 Mbaud. The DAC read back by the ADC was 4.4 to 9.4% high, cause unexplained (`am13e230/RESULTS-am13e230.md`).
- Stepper spun with sine microstepping (138 cycles per update with the TMU), three MSPM0 programs through a 13-line shim, and a radar parser on 62 of 62 replayed frames (`am13e230/README.md`, `docs/experiments/2026-10-09-am13e230-stepper-uln2003.md`, `docs/experiments/2026-10-09-am13e230-mspm0-driverlib.md`, `docs/experiments/2026-10-09-am13e230-radar-host-parser.md`).
- Fresh AI agents on blink and CoreMark: 3 of 3 passed with the repo's notes, 2 of 3 without (`am13e230/README.md`).
- Trigger to new PWM value in the current loop: 1.33 µs with the TMU, 4.74 µs in plain software (`control_loop` rows).
- MCAN0 in internal loopback carries 29-bit-identifier classic and CAN FD frames with bit-rate switching (1 Mbit/s nominal, 4 Mbit/s data from the 100 MHz CAN clock) with `DL_MCAN_*` calls only; the SysConfig output does not write the module clock divider, so call `DL_MCAN_setModuleClockDivider` (`ports/libcanard-am13/board/main.c`, `ports/libcanard-am13/logs/run1.txt`).
- Write the backup back with `restore_dslite.sh` (DSLite), read back equal (`ports/libcanard-am13/logs/restore.txt`). The transceiver pins of MCAN0 (PA12, PA11) were not checked on this board.
- micro-ROS Jazzy (rclc, Micro XRCE-DDS client, custom serial transport) runs bare metal on the AM13E23019 over the probe's serial port at 921,600 baud, built with arm-none-eabi-gcc 14.3.1 -Os against the SDK's GCC libraries: 88.1 kB of flash, 39.0 kB of RAM, 9 of 9 host checks in each of 3 runs (`ports/microros-am13/logs/size.txt`, `ports/microros-am13/logs/run3.txt`).
- The micro-ROS library is built by colcon with GCC and newlib, so the image is linked with GCC too; TI Arm Clang was not tried (`ports/microros-am13/README.md`, `ports/microros-am13/build.sh`).
- Write the micro-ROS backup back with `restore_dslite.sh` (DSLite); main flash and NONMAIN read back equal (`ports/microros-am13/logs/restore.txt`).
- ChibiOS's RT suite on this port runs 48 of its 51 cases; cases 8.2, 8.3 and 8.6 are compiled out by `chconf.h` (`ports/chibios-am13/logs/rt3.txt`).
- ChibiOS 21.11.5 RT on the AM13E230: 41.5 cycles for a semaphore wait and signal pair, about half the per-MHz rate of the STM32G4 report, `-flto` slower; cause not found (`ports/chibios-am13/logs/rt3.txt`, `ports/chibios-am13/logs/compare-g4-lto.txt`).
- probe-rs target file `ports/probe-rs-targets-ti/targets/AM13E230X_Series.yaml`: loads in probe-rs 0.32.0 and passes 13 host checks; not run on the board (`ports/probe-rs-targets-ti/logs/host-check.log`).
- A field update with two slots and rollback works in main flash with no NONMAIN write: bootloader in bank 0, slots in bank 1, confirm log in bank 0; write only the bank the code does not run from (`ports/uart-update-am13/README.md`).
- A reset that works while the image runs: write 0x05FA0004 to 0xE000ED0C with TI's OpenOCD over SWD, without halting (`ports/uart-update-am13/host/uu.py`).
- The update's start frame and end frame each took 30 ms on this board (suspected cause: the probe's serial bridge; not confirmed) (`ports/uart-update-am13/logs/measure1.txt`).
- SYSCTL SECSTATUS (0x400B2048) reads 0x00000001 with no bank swap set up (`ports/uart-update-am13/logs/secstatus.txt`).
- The SDK flash driver took 2,867 us per 2 kB sector erase and 72 us per 16-byte program on this board (`ports/uart-update-am13/logs/measure1.txt`).
- Not run: power at J10, energy per inference, ADC maximum rate, interrupt latency and GPIO toggle time.

<!-- ports:start (tools/render_ports.py) -->
## Ports that ran here

Code written for other chips and tools, brought to this board. The files to copy, the command and what you see for each are in `docs/ports.md`; the method and a prompt to port your own are there too. Works ran and did what it should; Runs in part names the part that ran.

| Port | Status | Result | Evidence |
|---|---|---|---|
| A radar frame parser on the LP-AM13E230 and SK-TDA4VM | Works | A radar frame parser in 882 bytes of C gives the same output on the LP-AM13E230 and SK-TDA4VM as the Mac parser. | `docs/experiments/2026-10-09-am13e230-radar-host-parser.md` |
| C2000 current-loop code on the LP-AM13E230 | Works | The same current-loop step, trigger to new PWM, runs about twice as fast on the LP-AM13E230 as on the LAUNCHXL-F2800137. | `docs/experiments/2026-10-11-current-loop-three-mcus.md` |
| CANopenNode on the LP-AM13E230 | Works | CANopenNode v4.1 runs on the LP-AM13E230's CAN FD controller in internal loopback: the LP-MSPM0G3519 port's host script passes 21 of 21 checks in each of 3 runs from a 36.6 kB image, with an SDO round trip of 0.51 ms. | `ports/canopennode-am13/README.md` |
| ChibiOS RT and a HAL skeleton (PAL, SERIAL) on the LP-AM13E230 | Works | ChibiOS 21.11.5 (RT kernel 7.0.6) runs on the LP-AM13E230's Cortex-M33 in 44.5 kB of flash and 20.8 kB of RAM at 200 MHz: its own RT test suite passes 48 of 48 cases in each of 3 resets at 2,232,392 context switches per second, and a new HAL skeleton with PAL and an interrupt-driven SERIAL driver passes 36 of 36 pin checks and a 5.25 kB echo with no errors in 3 of 3 runs. | `ports/chibios-am13/README.md` |
| Crash-dump kit for Cortex-M0+ and Cortex-M33: five boards, LP-MSPM0C1104 to LP-AM13E230 | Works | An open crash-dump kit for Cortex-M0+ and Cortex-M33: on a HardFault it saves the stacked frame, r4 to r11, both stack pointers and the top stack words into .noinit RAM and resets; a Mac decoder names the function and line from the ELF and refuses an ELF that is not the build that crashed. On the Cortex-M33 boards LP-MSPM33C321A and LP-AM13E230 the record also holds the reason, and stack overflows are named: 12 kinds of fault, 36 of 36 named on each in 3 runs. On three Cortex-M0+ boards, 3 runs each: records kept 15 of 15 on the LP-MSPM0L2228 and 18 of 18 on the LP-MSPM0L1306 and LP-MSPM0C1104, null call, unaligned load and undefined instruction named 9 of 9 on each, wrong ELF refused every time. Cortex-M0+ size: 1.47 kB of flash and 584 bytes of RAM (392 bytes in the small build for 1 kB parts). | `ports/crashdump-mspm0/README.md` |
| FT8 encoder and decoder (ft8_lib) on the LP-AM13E230 | Works | ft8_lib, the FT8 amateur-radio encoder and decoder, runs on the LP-AM13E230 from audio the host streams over the serial port: 33.7 kB of flash, 61.4 kB waterfall, one symbol of audio in 1.98 ms (81 times faster than live), a 15 s slot decoded in 0.37 to 1.54 s, and the same lines as the Mac build of the same code on 4 of 4 slots in each of 3 runs. | `ports/ft8-lib/README.md` |
| grblHAL on the LP-AM13E230 | Works | grblHAL, a G-code controller, runs on the LP-AM13E230 with a new minimal driver: 144.8 kB of flash, 32.8 kB of RAM, three axes of step and direction counted at the output pin, 33 of 33 host checks in each of 3 runs, 260 to 270 kHz kept at 90 percent delivery with every step counted. | `ports/grblhal/README.md` |
| h264bsd video decoder on TI microcontrollers | Works | h264bsd, an H.264 baseline decoder, runs unmodified on the LP-MSPM33C321A and LP-AM13E230 with every frame checksum equal to the Mac's. | `portability/h264/SOURCE.md` |
| libcanard (Cyphal/CAN) with CAN FD on the LP-AM13E230 | Works | libcanard 5.0 runs unedited on the LP-AM13E230's CAN FD block (MCAN0, internal loopback): 100 of 100 self-checks pass in each of 3 resets with output equal to the Mac's line by line, in a 45.6 kB image, and a 300-octet transfer takes 1,251 us as 5 CAN FD frames with bit-rate switching against 7,069 us as 44 classic frames. | `ports/libcanard-am13/README.md` |
| liquid-dsp signal-processing blocks on the LP-AM13E230 | Works | Six blocks of liquid-dsp v1.8.4 (FIR with Kaiser design, Butterworth IIR, NCO and mixer, FFT, AGC, QPSK round trip) run on the LP-AM13E230 in single-precision float: 179.3 kB of flash; all 13 compared outputs agree with the Mac build of the same test file in each of 3 runs (normalized error at most 3.1e-07, QPSK decisions and the 10-of-390 symbol error count exact). | `ports/liquid-dsp/README.md` |
| micro-ROS (ROS 2 Jazzy, rclc) on the LP-AM13E230 | Works | micro-ROS Jazzy runs bare metal on the LP-AM13E230's Cortex-M33 over the probe's serial port at 921,600 baud in 88.1 kB of flash and 39 kB of RAM: 9 of 9 host checks pass in each of 3 runs (counter 600 of 600 messages in 60 s with no gap, 300 of 300 echoes, 30 of 30 service calls), 779 to 837 ms from reset to a ready session. | `ports/microros-am13/README.md` |
| MLPerf Tiny reference models on the LP-AM13E230 Cortex-M33 (TFLite Micro) | Works | All four MLPerf Tiny int8 reference models run on the Cortex-M33 through TFLite Micro, every output equal to the same sources on the Mac: keyword spotting 51.7 ms with CMSIS-NN kernels (238.8 ms reference) and 91.6 percent on 4,890 clips, image classification 218.5 ms (671.8 ms) and 87.3 percent, anomaly detection 4.2 ms (13.1 ms) per window, visual wake words 597.5 ms with reference kernels (arena 98.3 kB spanning data RAM and SRAM3, flash 377.6 kB). Unofficial, the NPU was not used. | `ports/mlperf-tiny-tflm/README.md` |
| MSPM0 DriverLib programs on the LP-AM13E230 | Works | MSPM0 DriverLib GPIO, UART and timer PWM programs run on the LP-AM13E230 with their app code unchanged and a 13-line shim header. | `docs/experiments/2026-10-09-am13e230-mspm0-driverlib.md` |
| nanoMODBUS (Modbus RTU client and server) on the LP-AM13E230 | Works | nanoMODBUS v1.23.0 runs as a Modbus RTU client and server in one 29.0 kB image on the LP-AM13E230's Cortex-M33: 106 of 106 self-checks pass in each of 3 resets, over a UART in internal loopback and over an in-memory pipe, with a 10-register read taking 2.899 ms over the UART and 41.5 us over the pipe. | `ports/nanomodbus-am13/README.md` |
| Speex speech codec on the LP-AM13E230 | Works | Speex 1.2.1, the Xiph speech codec, runs on the LP-AM13E230 from 16-bit speech the host streams over the serial port: 122.5 kB of flash and about 16 kB of RAM; the chip's packets and decoded samples equal the Mac build of the same fixed-point code on 6,400 of 6,400 frames at 110 settings, and the codec checks passed in each of 3 runs (run 3 had one clock-check failure); narrowband quality 8 encodes in 38 percent of real time and decodes in 3 percent. | `ports/speex/README.md` |
| ST STM32G4 HAL examples on the LP-AM13E230 | Works | ST's STM32G4 HAL GPIO and UART examples run on the LP-AM13E230 through TI's HAL layer, with 3 and 7 lines added to ST's main.c. | `docs/experiments/2026-10-09-am13e230-stm32g4-hal-layer.md` |
| STM32 UART DMA receive with idle-line interrupt (MaJerle stm32-usart-uart-dma-rx-tx) on TI boards | Works | MaJerle's STM32 UART DMA example answers every test packet at 115200 baud on the LP-MSPM0G3519, G5187, L1306, C1104 and MSPM33C321A. | `docs/experiments/2026-10-19-stm32-usart-dma-port-matrix.md` |
| TI AM13 Hall FOC adapted to DRV8376EVM | Works | TI's Hall FOC firmware drives a motor closed loop through a DRV8376EVM, unloaded at 12.4 V, on the LP-AM13E230. | `am13e230/AGENTS.md` |
| UART firmware update with two slots and rollback on the LP-AM13E230 | Works | An own bootloader of 8,464 bytes updates the LP-AM13E230 over the backchannel serial port into two 128 kB slots with rollback, entirely in main flash with no NONMAIN write: an 11,632-byte image takes 0.53 s, a flipped bit is refused, an image that never confirms is rolled back, and in a reset test through the probe 22 resets landed during a write and a bootable image followed each (in 6 more tries the reset did not fire). | `ports/uart-update-am13/README.md` |
| Zephyr on the LP-AM13E230 | Works | Zephyr's hello_world reaches main and an image toggles the LED on the LP-AM13E230. | `docs/experiments/2026-10-09-am13e230-zephyr-upstream.md` |
| BoosterPack drivers (Educational MKII, Sharp128, Audio, Sensors MKII, NPU DSP) on LaunchPad kits of other families | Runs in part | Portable C cores for BoosterPacks ran: the Educational pack on the LP-MSPM0L1306 and LP-MSPM33C321A, the Sharp128 panel on the LP-MSPM0C1104, the Audio pack on the LP-AM13E230 and the Sensors pack on the LP-MSPM0G5187. The Educational, Sharp128 and Audio builds also build for the LP-MSPM0G3519, and the Educational and Sharp128 builds for the LP-MSPM0G3507. | `portability/boosterpacks/edumkii/RUN-LOG.md` |
| SimpleFOC motor-control library on the LP-AM13E230 with the DRV8376EVM | Runs in part | SimpleFOC's open-loop and Hall velocity loops ran on the LP-AM13E230 at 20 kHz PWM with the motor supply off, at 1,348 and 1,916 cycles a pass. | `ports/simplefoc/README.md` |
| TensorFlow Lite Micro example programs and CMSIS-NN unit tests on the LP-AM13E230 | Runs in part | The TFLM example programs run on the LP-AM13E230 Cortex-M33: hello_world and micro_speech answer 23 of 23 checks against the same app on the Mac in each of 3 runs with reference kernels and 3 with CMSIS-NN, and the examples' own unedited hello_world_test and micro_speech_test pass in 3 of 3 runs. One Invoke takes 32 us (hello_world float), 42 us (int8), 0.75 ms (one 30 ms audio window) and, for the keyword model, 36.8 ms with reference kernels and 10.6 ms with CMSIS-NN. The command image takes 131.8 kB of flash with reference kernels. Four of Arm's CMSIS-NN unit-test images (25 tests) passed; the other 8 were not run, and the 4 that ran did not start on every attempt. Person detection builds (334.7 kB flash, 83.0 kB arena on the Mac) and was not flashed. | `ports/tflm-examples/README.md` |
<!-- ports:end -->

## Where the evidence lives

`am13e230/README.md`, `am13e230/FAQ.md`, `am13e230/RESULTS-am13e230.md` and `data/results/am13e230.csv`. If you find something this file gets wrong on your board, the FAQ is where it should be corrected first.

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
