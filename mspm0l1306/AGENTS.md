# AI assistant notes for the TI LP-MSPM0L1306 LaunchPad development kit

The 4 kB of RAM runs out long before anything else, and that a few silent traps (stack size, Zephyr's heap, missing interrupt lines, one ignored SysConfig line) cost hours if nobody warns it. This file is the short list, each item comes from runs on one board unless it says otherwise.

Terms: [docs/vocab.md](../docs/vocab.md) and the [LP-MSPM0L1306 FAQ](FAQ.md) in the Fox Red Labs repo. In short: **SysConfig** is TI's tool that writes a chip's pin and clock setup code; **DriverLib** is TI's C library for the chip's parts; **NONMAIN** is the flash area that holds the chip's boot settings; **CoreMark** is a standard CPU speed test; **MessagePack** is a compact binary format for structured data; **MEM-AP** is the debug port the debugger uses to reach the CPU; **static allocation** means RAM is reserved when the program is built, not requested while it runs. 1 kB = 1,024 bytes. Checked 2026-10-06 on an Intel Mac, macOS 15.7.9, with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.26.3, xPack OpenOCD 0.12.0+dev and Zephyr 4.4.2, on one LP-MSPM0L1306.

**How to use it.** Copy this file into the top folder of your own project as `AGENTS.md`. Most coding assistants read that name; for one that reads `CLAUDE.md`, copy it under that name or add the line `@AGENTS.md` to your `CLAUDE.md`. Paths below in backticks starting `mspm0l1306/` or `data/` are in the Fox Red Labs repo; they are not in your copy, and links in this file only work inside that repo.

## The board

| Part | Fact |
|---|---|
| Chip | MSPM0L1306: Arm Cortex-M0+, 32 MHz from the internal oscillator, one flash wait state above 24 MHz (`mspm0l1306/README.md`) |
| Memory | 64 kB flash, 4 kB RAM. Flash was never the limit; RAM always was (`mspm0l1306/README.md`) |
| Not on the chip | No FPU, no divide instruction, no math accelerator, no AES, no random-number generator, no radio, no general-purpose DAC (only the comparator's 8-bit reference DAC). Hardware CRC is there (`data/results/mspm0l1306.csv`) |
| Interrupt lines | Only 0, 1, 2, 4, 9, 13, 15, 16, 18, 20, 24, 25 and 31 exist (`mspm0l1306/FAQ.md`) |
| LEDs | LED1 red on PA0 (on when the pin is low); LED2 color on PA26 red, PA13 green, PA27 blue (`mspm0l1306/zephyr/README.md`) |
| Buttons | S1 on PA18 (held at reset, starts TI's serial bootloader), S2 on PA14, S3 reset (`mspm0l1306/FAQ.md`) |
| Sensors | Light sensor (photodiode into op-amp 0, PA22, PA24, PA25); thermistor on PA15 (`data/results/mspm0l1306.csv`) |
| Serial | UART0 on PA8 (TX) and PA9 (RX). Jumpers J16 and J17 on XDS (right, as shipped) send it to the USB serial port; on BP (left) to the header pins (`mspm0l1306/FAQ.md`) |
| Debugger | XDS110 on the board, USB, two serial ports, no driver needed on a Mac (`mspm0l1306/README.md`) |

A labeled picture of every part: `mspm0l1306/img/board-tour.png`.

## Start here

| Step | This board |
|---|---|
| Whole route | `./start.sh mspm0l1306 blink --probe <serial>` does the rows below in order with no assistant (`docs/frl.md`); stops with FRL-E002 if several probes are plugged in and none is named |
| Tools | MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS (from CCStudio 21.0.1), SysConfig 1.26.3, xPack OpenOCD 0.12.0-7 (the first with `ti_mspm0.cfg`; `tools/frl` runs later versions only when named, as unvalidated), UniFlash 9.6.0 (`mspm0l1306/README.md`) |
| Probe serial | `python3 tools/frl/frl.py detect`, or `xdsdfu -e` from CCStudio's `ccs_base/common/uscif/xds110/` folder |
| Back up | `python3 tools/benchmark/backup.py save mspm0l1306 --probe <serial>` (tested recipe: main flash and NONMAIN read twice and compared; NONMAIN is never written back) |
| Build TI's blink | `cp -R <SDK>/examples/nortos/LP_MSPM0L1306/driverlib/gpio_toggle_output .` then `make -C gpio_toggle_output/ticlang MSPM0_SDK_INSTALL_DIR=<SDK> SYSCONFIG_TOOL=/Applications/ti/sysconfig_1.26.3/sysconfig_cli.sh TICLANG_ARMCOMPILER=/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS GCC_ARMCOMPILER=` (3.3 s) |
| Flash | `openocd -f interface/xds110.cfg -c "adapter serial <serial>" -c "adapter speed 2500" -f target/ti_mspm0.cfg -c init -c "reset halt" -c "program gpio_toggle_output/ticlang/gpio_toggle_output.out verify" -c "reset run" -c shutdown` (0.6 s) |
| Check | `python3 tools/check/blink.py --board mspm0l1306 --probe <serial>` |
| Restore | `python3 tools/benchmark/backup.py restore <backup folder> --probe <serial>` |

The pattern is the delay in `gpio_toggle_output.c`. TI's example drives the red channel of LED2 (PA26); LED1 on PA0 is not an output in it, so a person should watch LED2. A pin read through the probe on 2026-10-13 showed PA26 toggling and PA0 not enabled.

## If you see this

| What you see | Cause | Do this | Check |
|---|---|---|---|
| `wrong # args: should be "error message ?stacktrace?"` after `mspm0_mass_erase` | The script's reset helper throws after the erase has happened | Ignore it and load an image with DSLite or OpenOCD | The next load works |
| `DAP Connection Error. This could be caused by the device having gone to low power mode.` | The image enters SHUTDOWN right after boot, so no debugger can attach | Hold S1 (PA18), press and release S3, keep S1 held 2 more seconds, then flash a non-sleeping image at once. Unplug and replug USB afterwards | OpenOCD attaches within a second |
| `error: 'IOMUX_PINCM38' undeclared here (not in a function)` | Zephyr 4.4.2's GPIO driver has the 80-pin MSPM0L222x pin table | Build with the out-of-tree board in `mspm0l1306/zephyr/` (`-DBOARD_ROOT`) | Blinky builds |
| ``region `RAM' overflowed`` (Zephyr sample) | Sample defaults need 6.1 to 17 kB of RAM | Cut stacks and buffers as in `mspm0l1306/zephyr/extra/README.md` | Image links |
| `run placement with alignment fails for section ".bss" size 0x1458` | TI's `FreeRTOSConfig.h` for this board asks for a 3 kB heap | Use static allocation and small task stacks (`mspm0l1306/freertos/README.md`) | Image links |
| `symbol "interruptVectors" redefined` (the three `bsl_software_invoke_app_demo_*` examples) | The examples clash at link | Skip them. 14 of 170 SDK examples do not build from a terminal | The other 156 build |
| Serial shows the boot text twice | Each new OpenOCD connection resets and restarts the program | Read results in the OpenOCD connection that started it, or use the serial port | One boot line |
| The first serial line after an OpenOCD flash or `reset run` is unreadable, later lines are fine | `ti_mspm0.cfg` resets the chip again as it examines it; the cut byte leaves the receiver out of step until the line pauses | Do not judge a program by its first line after a flash; check a line it repeats (`mspm0l1306/bench/logs/console-garble-2026-12-23/captures.txt`: garbled 18 of 20, and 0 of 20 with one reset) | Later lines read right |
| Sleep current stays near 2.6 mA in any power mode, or a SysTick count does not stop in STANDBY0 | OpenOCD's MSPM0 script sets a force-active request in the chip's power debug port (DPREC) when it attaches and leaves it set on exit; other debuggers: see the FAQ's 2.6 mA entry | Unplug and replug USB, or run `openocd -f interface/xds110.cfg -c "adapter speed 2500" -f target/ti/mspm0.cfg -c "mspm0x.cpu configure -defer-examine" -c "init; mspm0x.dap apreg 4 0x00 0x0; mspm0x.dap dpreg 0x4 0x0; shutdown"`: it clears the request without a reset. Then measure (these runs checked SysTick, not current) | The CPU clock stops in STANDBY0: about 134 thousand SysTick ticks per 1 s wake against 15.3 million while held (`docs/research/forum-queue/evidence/2026-12-31-openocd-10217/how.md`) |
| Serial port silent on the shipped demo | The out-of-box demo sends nothing until asked | Send `81 AB 6C 69 67 68 74 45 6E 61 62 6C 65 C3 0A` at 115200 baud | Light readings stream |
| Wire from PA8 to PA9 returns nothing | J16 and J17 on XDS route the UART to the USB port | Move both to BP (left), wire J1 pin 4 to J1 pin 3 | Bytes come back |
| Ported example blinks at -O0 but not at -O2 | A global polled without `volatile` | Add `volatile` | LED blinks at -O2 |
| ST's `BSP_LED_On` turns LED1 off | LED1 (PA0) is on when the pin is low; ST's call drives it high | Write the pin low yourself, or invert in your code (`portability/shim/stm32hal_on_mspm0/PERIPHERALS-mspm0l1306.md`) | The LED lights; pin reads 0 |
| `HAL_GPIO_EXTI_Callback` never fires for a pin above 15 | ST passes the pin as 16 bits; the layer skips pins 16 to 31 | Use a pin from PA0 to PA15 for interrupts (`portability/shim/stm32hal_on_mspm0/logs/mspm0l1306/selftest_small-run1.log`, row T2 on PA0) | 5 callbacks for 5 edges |
| A pulse total reads one short at a wake that falls on a pulse | The wake timer and the pulse timer share a clock; the wake reads just before the pulse is counted | Read one tick later, or allow 1 (`logs/mspm0l1306/meter_sleep-run1.log`) | Total is exact at the next wake |
| ST's LPTIM counter total is wrong after a wrap | ST's counter runs 0 to ARR, so it wraps every ARR plus 1 pulses | Sum as wraps x (ARR + 1) + counter (`logs/mspm0l1306/dev-period1000/meter_count1000-run1.log`, 9 short after 10 wraps) | Total equals the generator's count (`logs/mspm0l1306/meter_count1000-run1.log`) |
| ST's `IWDG_Reset` (STM32CubeG0) prints nothing after its start and the watchdog never starts | The example first measures the LSI clock with a timer capture; the layer used to map no LSI capture, so the program waited inside `main` (halted at pc 0x7fc, 2026-12-08) | The layer now counts LFCLK with the frequency counter and answers ST's two captures (the G3519 stand-in); the example builds for this board, not run on it since, so use `HAL_IWDG_Init` from your own start-up until it is (the self-test's watchdog row passes) | `portability/shim/stm32hal_on_mspm0/logs/mspm0l1306/st_iwdg_reset-run1.log` stops after the trace line (logs from before the stand-in) |
| STANDBY0 board current far above 0.17 mA | One of: LED lit (+4.2 mA), pin against a 2.2 k pull-up (+1.33), pending interrupt (+1.23), ADC repeating (+1.07), debugger since power-on (+0.99), policy never set (+0.86), 12 floating inputs (+0.7 to 1.0) | Remove them one at a time and measure the difference; see the FAQ's STANDBY0 table for the smaller ones | Run 2026-12-31, macOS 26.5.1, TI Arm Clang 5.1.1.LTS, SDK 2.11.00.07, 3 captures each, base 173.5 µA over 9; whole-board figures, one board, a 2.2 k control 11 % under Ohm's law (`docs/research/forum-queue/evidence/2026-12-31-mspm0-standby-causes/l1306-rerun/how.md`) |

Traps shared with other boards: TRAPS.md.

## Rules for the assistant

1. **After any clock change in SysConfig, read `CPUCLK_FREQ`** in the generated `ti_msp_dl_config.h`. With the clock tree on, `system.clockTree["SYSOSC"].frequencySelect` wins and `SYSCTL.SYSOSC_Freq` is ignored without a warning (`mspm0l1306/FAQ.md`).
2. **For sensors, keep the ADC sample window long.** TI's 8-cycle window reads the thermistor 1.7% low against a 64-cycle reading; 2 cycles reaches 1.99 million samples a second but reads 9.9% low (`mspm0l1306/FAQ.md`).
3. **Do not trust the internal temperature sensor.** It read about -165 °C with this chip's factory calibration. Use the thermistor on PA15 (`mspm0l1306/FAQ.md`).
4. **UART:** every byte was right up to 4.5 Mbaud and from 6.4 to 10.67 Mbaud; 5 to 6 Mbaud fails. At 12 Mbaud `DL_UART_configBaudRate` sets a divisor of 0 and nothing is sent, with no error (`mspm0l1306/FAQ.md`).
5. **FreeRTOS:** TI's settings file for this board needs 5.4 kB of RAM. Use static allocation and size each task's stack from stack analysis (44 words worst case for a task that sleeps; 48 words, 192 bytes, ran with 11 tasks; TI's setting is 128): a one-task blink then uses 0.98 kB (`mspm0l1306/freertos/README.md`).
6. **ThreadX:** define `TX_TIMER_PROCESS_IN_ISR` (`ports/threadx-mspm0/board/tx_user.h`). Otherwise the system timer thread's 1,024-byte stack puts the test image at 4.35 kB of RAM against the chip's 4 kB (`ports/threadx-mspm0/logs/size.txt`).
7. **STANDBY0 current on the probe-powered board.** A 1 Hz TIMG0 wake reads 0.174 mA at 3.3 V (whole board, PA1 high); a 1,024 Hz ADC wake adds about 1.7 µA and a 1 kB flash erase and write each second about 26 µA (`ports/standby-energy-mspm0l1306/logs/rerun-2026-12-31/summary-SLEEPCFG.txt`). Read with `tools/energytrace/etcap.py`, which counts samples with no tick as zero.
8. **EnergyTrace runs native on Apple Silicon.** `python3 tools/energytrace/etcap.py --serial <probe serial>` uses libusb, no CCStudio or Rosetta; the mean of three 10 s captures was within 0.2 percent of the CCStudio driver's (`docs/experiments/2026-12-21-energytrace-native-usb/native1.json`). `--backend ti` re-launches under Rosetta (`mspm0l1306/bench/power/2026-12-21-apple-silicon/run1.log`). Never `--list` on a shared bench (`ports/standby-energy-mspm0l1306/logs/TICK-SLEEPCFG-run2.txt`).
9. **A counted flash image keeps its good and bad round counts in flash** because a debugger attach clears RAM; read them at 0x8400 (`ports/standby-energy-mspm0l1306/logs/count-read-2.txt`).
10. **HardFault record:** the crash-dump kit ran here: 18 of 18 records kept with a good CRC (6 fault kinds, 3 runs, reset cause 0x1d), faults 1 to 3 named 9 of 9, an NMI pended from software caught 3 of 3, 8,911 cycles from handler entry to reset request (faults 1 to 3 and the NMI), and the kit's 584-byte block is 14 percent of the 4 kB of RAM (`ports/crashdump-mspm0/logs/final-mspm0l1306/run-summary.txt`, `build.txt`).
11. **The stack-overflow test waits up to 60 s** before the chip resets and prints the record: do not reset the board by hand sooner (`ports/crashdump-mspm0/logs/final-mspm0l1306/SUMMARY.md`).
12. **Zephyr's flash write does not check that the cell is erased.** A different pattern written onto a programmed word returns 0 and the word reads all zero bits; erase the sector first. Cause: driver does not check the cell (`ports/zephyr-mspm0-flash-driver/logs/g3507/boundary.txt`, `ports/zephyr-mspm0-flash-driver/logs/g3507/second-way-openocd-read.txt`).
13. **Zephyr's flash driver test does not link and the nvs sample is tight.** The driver test overflows RAM by 5.8 kB; the nvs sample overflows by 1.0 kB until logging is off and stacks are cut (`ports/zephyr-mspm0-flash-driver/logs/l1306/build-sizes.txt`).
14. **Zephyr's proposed GPAMP driver (pull request 127032, head f0859825d) runs here by overlay.** The pull request does not enable it for this chip. Build with the out-of-tree board in `mspm0l1306/zephyr/` (`-DBOARD_ROOT`; full command in `ports/zephyr-mspm-open-prs/build-l1306.sh`). Add the node with `ports/zephyr-mspm-open-prs/overlays/l1306-gpamp.overlay` and trim RAM with `ports/zephyr-mspm-open-prs/overlays/l1306-small.conf` (stock settings overflow by 1,376 B, `ports/zephyr-mspm-open-prs/logs/build/gpamp-lp_mspm0l1306.first-error.txt`; trimmed: 3,408 B of RAM, `ports/zephyr-mspm-open-prs/logs/build/gpamp-small-lp_mspm0l1306.txt`). `tests/drivers/opamp/opamp_api` passes 2 of 2 tests in 3 of 3 captures; nothing was wired to the output pin, so no analog level was checked (2026-12-14, `ports/zephyr-mspm-open-prs/logs/l1306/gpamp-opamp_api.txt`).
15. **probe-rs 0.32.0 cannot reach this chip when it is blank or asleep; a build from git can.** 0.32.0 fails `read`, `reset` and `download --verify` with "Target device responded with a FAULT response", 3 of 3 each, with main flash erased and in STANDBY0. Commit ded8603d passes each 3 of 3 and does not reset the chip on attach. Never add `--connect-under-reset` (fails 3 of 3) (`mspm0l1306/logs/probe-rs-asleep-2026-12-29/README.md`).

## What fits in 4 kB of RAM

| Program | RAM | Fits? |
|---|--:|---|
| TI blink example | 256 B | yes |
| CoreMark, standard 2 kB data, bare metal | 3.9 kB | yes, 144 B spare |
| 8k-parameter room-occupancy neural net | 2.2 kB plus 548 B stack | yes, 84 to 100 ms per answer |
| 30k-parameter neural net | over 4 kB | no |
| FreeRTOS one-task blink, static | 0.98 kB | yes |
| Zephyr hello_world | 3.7 kB | yes, 264 B spare |
| Eclipse ThreadX 6.5.2: four threads, mutex, queue, semaphore and event flags (22.5 kB flash) | 3.0 kB | yes; upstream's defaults need 4.2 kB and do not fit |
| Zephyr shell, logger, synchronization, as shipped | 6.1 to 17.0 kB | no; trimmed versions fit (the shell has 48 B left) |

Sources: `mspm0l1306/README.md`, `mspm0l1306/zephyr/README.md`, `mspm0l1306/freertos/README.md`, `ports/threadx-mspm0/logs/size.txt`.

## Measured speeds, for sanity checks

CoreMark 78.27 per second at 32 MHz with TI Arm Clang -O3 (2.446 per MHz). CoreMark's own printout says `Iterations/Sec : 83` here, because float printing is off to save RAM; compute the score from the tick count instead. Under Zephyr with GCC: 59.70. Interrupt entry: 25 to 28 cycles bare metal, 119 to 137 under Zephyr. A 256-point q15 FFT with TI's CMSIS-DSP: 2.25 ms. ThreadX 6.5.2 at 32 MHz: 272 cycles per thread switch, 389 for a semaphore put to a waiting higher-priority thread, 477 from interrupt to thread (`mspm0l1306/README.md`, `mspm0l1306/FAQ.md`, `mspm0l1306/zephyr/README.md`, `data/results/mspm0l1306.csv`, `ports/threadx-mspm0/logs/run1.txt`).

## Next

Start at `mspm0l1306/README.md` for the full bring-up, and `mspm0l1306/FAQ.md` for each problem with its exact error and fix. If you find something this file gets wrong on your board, the FAQ is where it should be corrected first.

## Check a blink without looking

After a flash, prove the LED pin is toggling through the debugger: `python3 tools/check/blink.py --board mspm0l1306 --probe <your probe serial>` from the repository root (xPack OpenOCD; it reads the GPIO registers for 3 s and never writes). PASS means an LED pin enabled as an output changed state; it passed on this board on 2026-10-13. This is the check to paste into a report.

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-09. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- State "SHUTDOWN after boot": An image enters SHUTDOWN right after boot: DAP Connection Error, low power mode (`mspm0l1306/FAQ.md`)
- State "watchdog reset loop": A window-watchdog example resets the chip every few milliseconds: Could not find MEM-AP (`mspm0l1306/FAQ.md`, `ports/cms32/README.md`)
- State "deep-sleep or silent": A deep-sleep port with only the watchdog timer as wake source (ran, woke every 0.997 s) (`ports/msp430-to-mspm0/lpm3-wake/PORT.md`, 2026-10-21)
- State "deep-sleep or silent": TI timx_timer_mode_periodic_standby enters STANDBY: every debugger read answers ack 4, and a reset pulse with a halt does not catch it (`docs/experiments/2026-11-06-mspm0l1306-live-chip-view.md`, 2026-11-06)
- State "deep-sleep or silent": Found silent: OpenOCD could not attach (FRL-E006), frl identify saw no answer on SWD or JTAG (FRL-E010), an OpenOCD reset halt returned nothing; the same signature as the STANDBY lockup. Which image was on the board is not known (the last recorded run was the 2026-11-06 live chip view). Recovered the same day with the DSLite method below: the chip answered after the write; DSLite's own verify step fails with 'Memory map prevented reading 0x0000FFF8', so the proof is an OpenOCD read-back (backup.py save), which matched the written image (`mspm0l1306/FAQ.md`, 2026-11-08)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

**State: SHUTDOWN after boot**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Hold S1 (PA18), press and release S3 (reset), keep S1 held 2 s, then flash a non-sleeping image at once; replug USB afterwards (for the SHUTDOWN lockup; the chip then starts in the ROM bootloader until a plain power cycle) | hands | proven | `mspm0l1306/FAQ.md`, `mspm0l1306/AGENTS.md`, date not recorded |

<details>
<summary>Also tried, did not work (1)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| OpenOCD mailbox mass erase (for the SHUTDOWN lockup: OpenOCD exits when the debug port fails to answer) | remote | failed | `mspm0l1306/FAQ.md`, date not recorded |

</details>

**State: watchdog reset loop**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| OpenOCD mailbox mass erase (mspm0_mass_erase) (for the watchdog reset loop) | remote | proven | `mspm0l1306/FAQ.md`, date not recorded |

**State: deep-sleep or silent**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| DSLite flash from UniFlash 9.6.0 with a non-sleeping image and the board ccxml (for the STANDBY lockup; the first try worked, no hands; second success 2026-11-08 (the 2026-11-02 backup image written back; expect DSLite's verify to fail at 0xFFF8 and check with backup.py instead; the image path must contain no space)) | remote | proven | `docs/experiments/2026-11-06-mspm0l1306-live-chip-view.md`, 2026-11-08 |
| uhubctl power-off of the probe port (the tick counter restarted; the hub location is not recorded; only on a port that cuts power, not 20-1.4 port 2, which keeps it) | remote | proven | 2026-10-21 |

USB hub ports recorded for this board:

- The probe's hub port does not cut power, 2026-10-27. SRAM marker test: a word written at 0x20000FF0 through the DAP (no CPU connect, no reset) survived a 15 s `uhubctl -a off`; the chip and the XDS110 kept power. The port does drop the data link: the probe leaves USB within 1 s and is back 1.0 s after `on` on every port of this hub (nine ports tried), and the first debugger connect after a cut answers Error -261, the second works.

<!-- recovery:end -->

<!-- ports:start (tools/render_ports.py) -->
## Ports that ran here

Code written for other chips and tools, brought to this board. The files to copy, the command and what you see for each are in `docs/ports.md`; the method and a prompt to port your own are there too. Works ran and did what it should; Runs in part names the part that ran.

| Port | Status | Result | Evidence |
|---|---|---|---|
| BitNetMCU handwriting AI on MSPM0 | Works | BitNetMCU handwriting models read all 10 test digits right on the LP-MSPM0G3507 and LP-MSPM0L1306, the same answers as on a Mac. | `ports/bitnetmcu/README.md` |
| Cmsemicon CMS32 examples on the LP-MSPM0L1306 | Works | Cmsemicon CMS32 examples run on the LP-MSPM0L1306 through one glue layer: 34 of 34 ran; 21 checked, 13 show nothing a probe can see. | `ports/cms32/README.md` |
| Crash-dump kit for Cortex-M0+ and Cortex-M33: five boards, LP-MSPM0C1104 to LP-AM13E230 | Works | An open crash-dump kit for Cortex-M0+ and Cortex-M33: on a HardFault it saves the stacked frame, r4 to r11, both stack pointers and the top stack words into .noinit RAM and resets; a Mac decoder names the function and line from the ELF and refuses an ELF that is not the build that crashed. On the Cortex-M33 boards LP-MSPM33C321A and LP-AM13E230 the record also holds the reason, and stack overflows are named: 12 kinds of fault, 36 of 36 named on each in 3 runs. On three Cortex-M0+ boards, 3 runs each: records kept 15 of 15 on the LP-MSPM0L2228 and 18 of 18 on the LP-MSPM0L1306 and LP-MSPM0C1104, null call, unaligned load and undefined instruction named 9 of 9 on each, wrong ELF refused every time. Cortex-M0+ size: 1.47 kB of flash and 584 bytes of RAM (392 bytes in the small build for 1 kB parts). | `ports/crashdump-mspm0/README.md` |
| EasyLogger on the LP-MSPM0L1306 | Works | EasyLogger runs on the LP-MSPM0L1306 with a 256-byte line buffer and direct output: 257 of 257 checks in each of 3 runs, board output equal to the same console on the Mac line for line; 12.2 kB flash, 1.8 kB RAM; upstream's default configuration needs 12.5 kB of RAM and does not fit; the output lock masks interrupts for up to 3.8 ms. | `ports/easylogger/README.md` |
| Eclipse ThreadX on the LP-MSPM0L1306 | Works | Eclipse ThreadX 6.5.2 runs on the LP-MSPM0L1306 in 3.0 kB of RAM: four threads, a mutex, a queue, a semaphore and event flags pass 17 of 17 host checks in each of 3 runs; a switch between ready threads takes 272 cycles (8.5 us), interrupt to thread 477 cycles (14.9 us). | `ports/threadx-mspm0/README.md` |
| emlearn (scikit-learn models in C) on the LP-MSPM0L1306 | Works | emlearn 0.23.2 runs a scikit-learn random forest and a 64-24-10 neural network on the LP-MSPM0L1306: all 450 test digits got the same class as scikit-learn in each of 3 runs; forest 0.19 ms, network 11.9 ms, 37.5 kB flash. | `ports/emlearn/README.md` |
| FreeRTOS in 4 kB of RAM on the LP-MSPM0L1306 | Works | FreeRTOS runs on the LP-MSPM0L1306 in 4 kB of RAM: the blink uses 1 kB. | `docs/experiments/2026-10-06-mspm0l1306-freertos-4kb.md` |
| MSP430FR2433 code examples on the LP-MSPM0L1306 | Works | Three MSP430FR2433 FRAM examples ran on the LP-MSPM0L1306: a persistent counter, a watchdog wake from LPM3 and a UART echo in LPM3. | `ports/msp430-to-mspm0/README.md` |
| MSPM0 examples moved up and down the family | Works | MSPM0 examples move between family members with only the SysConfig device changed (SysConfig is TI's pin and peripheral setup tool): all 133 images that built and write nothing outside main flash and SRAM ran on the LP-MSPM0L1306. | `portability/README.md` |
| nanopb (Protocol Buffers) on the LP-MSPM0L1306 | Works | nanopb 0.4.9.3 encodes and decodes Protocol Buffers on the LP-MSPM0L1306 in 7.2 kB of flash and no heap: Google's Python protobuf library got 1,000 of 1,000 valid messages and 200 of 200 malformed frames right in each of 3 runs. | `ports/nanopb/README.md` |
| Rust (embassy-mspm0) on the LP-MSPM0L1306 | Works | A Rust blinky and a serial hello run on the LP-MSPM0L1306 with embassy-mspm0. | `ports/rust-mspm0/README.md` |
| ST's STM32 HAL on TI boards through one porting layer: MSPM0, MSPM33 and the layer's other targets | Works | ST's HAL and LL calls run on six more TI boards through one layer: ST's own example programs ran with no source line changed on the LP-MSPM0G3519, G5187, L2228, L1306, C1104 and LP-MSPM33C321A, each board's self-test passes in 3 logs and again on the merged layer (23, 36, 23, 15, 14 and 15 checks). | `portability/shim/stm32hal_on_mspm0/README.md` |
| STANDBY0 timer-wake current on the LP-MSPM0L1306, read with the board's own EnergyTrace probe | Works | A 1 Hz timer wake from STANDBY0 on the LP-MSPM0L1306 reads 0.174 mA at 3.3 V for the whole board; 1,024 ADC wakes a second read 0.175 mA, 1.7 uA above that where 20 to 50 uA was expected (cause not found); a 1 kB flash erase and write each second reads 0.199 mA, 25.5 uA more. | `ports/standby-energy-mspm0l1306/README.md` |
| STM32 UART DMA receive with idle-line interrupt (MaJerle stm32-usart-uart-dma-rx-tx) on TI boards | Works | MaJerle's STM32 UART DMA example answers every test packet at 115200 baud on the LP-MSPM0G3519, G5187, L1306, C1104 and MSPM33C321A. | `docs/experiments/2026-10-19-stm32-usart-dma-port-matrix.md` |
| TI's MSPM0 DriverLib examples built and run with GCC | Works | TI's MSPM0 DriverLib examples build and run with GCC from a terminal: all 224 no-RTOS examples with a GCC makefile built unchanged. | `portability/toolchains/gcc-mspm0/README.md` |
| TinyMaix MNIST on the LP-MSPM0L1306 | Works | TinyMaix's int8 MNIST model runs on the LP-MSPM0L1306 in 986,485 cycles (30.8 ms) per image, 11.7 kB flash and 2.6 kB RAM: 600 of 600 classes equal TinyMaix built for the Mac, accuracy 95.0 percent; upstream's default scratch sizes do not fit in 4 kB. | `ports/tinymaix/README.md` |
| Zephyr in 4 kB of RAM on the LP-MSPM0L1306 | Works | Zephyr runs on the LP-MSPM0L1306 in 4 kB of RAM: hello_world, blinky and CoreMark. | `docs/experiments/2026-10-06-mspm0l1306-zephyr-4kb.md` |
| Zephyr's proposed MSPM0 flash driver, tested on four LaunchPad kits | Works | The flash driver of open Zephyr pull request 91500 erases, writes and reads correctly on the LP-MSPM0G3507, LP-MSPM0L2228 and LP-MSPM0L1306, and the MSPM33 commits of pull request 127578 do the same on the LP-MSPM33C321A, each over 3 resets. On all four, writing a different pattern onto a word that already holds data returns 0 and leaves the word at all zero bits; the driver does not check for an erased word, so erase the sector first. | `ports/zephyr-mspm0-flash-driver/README.md` |
| BoosterPack drivers (Educational MKII, Sharp128, Audio, Sensors MKII, NPU DSP) on LaunchPad kits of other families | Runs in part | Portable C cores for BoosterPacks ran: the Educational pack on the LP-MSPM0L1306 and LP-MSPM33C321A, the Sharp128 panel on the LP-MSPM0C1104, the Audio pack on the LP-AM13E230 and the Sensors pack on the LP-MSPM0G5187. The Educational, Sharp128 and Audio builds also build for the LP-MSPM0G3519, and the Educational and Sharp128 builds for the LP-MSPM0G3507. | `portability/boosterpacks/edumkii/RUN-LOG.md` |
| One app, three ways: DriverLib, TI Drivers and Zephyr | Runs in part | The same 81-line app builds three ways on the LP-MSPM0L1306, and the DriverLib and Zephyr builds ran with the same readings. It builds on the LP-MSPM0G3507 too. | `portability/three-ways/README.md` |
| PikaPython bytecode on the LP-MSPM0L1306 | Runs in part | PikaPython precompiled to bytecode on the Mac runs on the LP-MSPM0L1306's 4 kB of RAM: 62,984 B of flash (no parser, no prompt), 6 of 7 test programs match CPython in each of 3 runs, but a function calling itself, a list or a try/except does not work, and a 10,000-pass loop takes 5.7 s. The on-board prompt build does not fit (76,824 B against 65,528 B). | `ports/pikapython/README.md` |
<!-- ports:end -->
