# AGENTS.md for the TI LP-MSPM0G3507 LaunchPad: what an AI coding assistant needs to know

Know this first: the chip has no floating-point unit and no neural accelerator, TI's examples end in a breakpoint that crashes a board with no debugger attached, and Zephyr, Arduino and display work on it each have a few silent traps. This file is the short list, each item from runs on one borrowed board unless it says otherwise.

Terms: [docs/vocab.md](../docs/vocab.md) and the [LP-MSPM0G3507 FAQ](FAQ.md) in the Fox Red Labs repo. In short: **SysConfig** is TI's tool that writes a chip's pin and clock setup code; **DriverLib** is TI's C library for the chip's parts; **MATHACL** is the chip's math accelerator; **CoreMark** is a standard CPU speed test; **LVGL** is a graphics library for small screens; **west** is Zephyr's build and flash tool; **NONMAIN** is the flash area that holds the chip's boot settings. 1 kB = 1,024 bytes. Checked 2026-10-05 and 2026-10-06 on an Intel Mac, macOS 15.7, with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.26.3, CCStudio 21.0.1, xPack OpenOCD 0.12.0-7 and Zephyr 4.4.2, on one borrowed LP-MSPM0G3507.

**How to use it.** Copy this file into the top folder of your own project as `AGENTS.md`. Most coding assistants read that name; for one that reads `CLAUDE.md`, copy it under that name or add the line `@AGENTS.md` to your `CLAUDE.md`. Paths below in backticks starting `mspm0g3507/` are in the Fox Red Labs repo, where the evidence for each line lives; they are not in your copy, and links in this file only work inside that repo.

## The board

| Part | Fact |
|---|---|
| Chip | MSPM0G3507: Arm Cortex-M0+, 80 MHz, 128 kB flash, 32 kB RAM (`mspm0g3507/mcu-bench/README.md`) |
| On the chip | Math accelerator, hardware AES and CRC, DAC; no floating-point unit (one float multiply-add costs about 290 cycles) and no neural accelerator (`mspm0g3507/mcu-bench/README.md`) |
| LEDs | An RGB LED; TI's blink already sets up all three colors |
| Buttons | S1 on PA18, active-high (`mspm0g3507/FAQ.md`) |
| Serial | UART0 on PA10 and PA11 through the probe; PA10 also reaches the serial bridge via jumper J21. The port ending in 1 (`/dev/cu.usbmodem<probe serial>1`) is the chip's UART at 115200 8N1 (`mspm0g3507/FAQ.md`) |
| Test wires | PWM check PA12 to PA13 (J4 pins 32 and 31) |
| Debugger | XDS110 on the board; a Mac sees a probe and two serial ports with no driver. Check it with `xdsdfu -e` (`mspm0g3507/FAQ.md`) |

## Start here

| Step | This board |
|---|---|
| Tools | MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.26.3, CCStudio 21.0.1, xPack OpenOCD 0.12.0-7, Zephyr 4.4.2 |
| Probe serial | `/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xdsdfu -e` |
| Back up | No tested backup command; read the whole flash with DSLite before the first write. No `backup.py` recipe exists for this board |
| Build TI's blink | `cp -R <SDK>/examples/nortos/LP_MSPM0G3507/driverlib/gpio_toggle_output .` then `mspm0g3507/mcu-bench/sdk-common/sdkmake.sh gpio_toggle_output/ticlang` (TI's makefile with the default macOS paths). Or the scripted Zephyr route below |
| Flash | OpenOCD with the Zephyr tree's board file: `openocd -s <OCD>/openocd/scripts -f boards/ti/lp_mspm0g3507/support/openocd.cfg -c "adapter serial <serial>" -c init -c "reset halt" -c "program <file>.out verify" -c mspm0_board_reset -c shutdown` |
| Zephyr route | `west build -p always -b lp_mspm0g3507 samples/basic/blinky -d ../build-blinky`, then `west flash -d ../build-blinky --openocd "$OCD/bin/openocd" --openocd-search "$OCD/openocd/scripts"`, then `mspm0_board_reset` (`mspm0g3507/zephyr/setup-intel-mac.sh`; about 3 min from clean) |
| Check | `python3 tools/check/blink.py --board mspm0g3507 --probe <serial>` (pins from TI's blink example; not run on this board) |
| Restore | `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`: four restores of one backup on 2026-12-13, each read back equal (`tools/frl/logs/2026-12-13-faults/g3507-restore-cycle-1.txt` to `-4.txt`) |

In CCStudio with Claude Code driving, the blink was running 149 s after the board was seen (`data/results/mspm0g3507.csv`).

## If you see this

| What you see | Cause | Do this | Check |
|---|---|---|---|
| A timer is dead after STOP or STANDBY | TIMG6, TIMG7 and TIMG12 are in PD1 and lose their registers | Set the timer up again on wake, or use TIMG0 or TIMG8 | CTRCTL enable bit reads 1 after the wake (PWREN reads 1 either way) (`docs/research/forum-queue/evidence/2026-12-31-zephyr-122127/how.md`) |
| Short pulses do not wake the chip from STOP2 or STANDBY | Pins are sampled at 32 kHz, or not at all in STANDBY1 | `DL_GPIO_enableFastWakePins`, and wait for the pin to go high again before the next sleep (GPIO_ERR_01) | A pulse of 9 µs wakes it every time (`docs/research/forum-queue/evidence/2026-12-31-embassy-7513/how.md`) |
| `west sdk install` prints an empty list on an Intel Mac | Zephyr SDK 1.0.1 has no Intel macOS build | Use the Arm compiler from SDK 0.17.4 with `ZEPHYR_TOOLCHAIN_VARIANT=cross-compile` and the prebuilt xPack OpenOCD (`mspm0g3507/zephyr/README.md`) | `west build` finds the compiler |
| Zephyr blinky does not blink after a debugger soft reset | The chip sits in the NMI handler | Run `mspm0_board_reset`, or press reset | LED blinks |
| An `aes_*`, `crc_*`, `dma_*`, `mathacl_*` or `adc12_*_dma` example HardFaults with no debugger | TI ends them with `__BKPT(0)` | Attach the debugger with halting on, or ignore the end state | No fault after the work is done |
| Board gone after `sysctl_power_policy_sleep_to_standby` or `timx_timer_mode_pwm_x_trig_stop_restore` | The low-power example cuts the debug link | Unplug and replug USB | `xdsdfu -e` lists the probe |
| `fatal error: 'main.h' file not found` (ported STM32 project) | The initializer does not put `Inc/` on the include path | Add `-I"${PROJECT_ROOT}/Inc"` | Build proceeds |
| `error: unknown type name 'uint32_t'` in `Src/system_stm32g0xx.c` | The port removed ST's header that pulled in `stdint.h` | Add `#include <stdint.h>` | Build proceeds |
| `make` in `Debug/` stops with `invalid option -- O` | Apple's `make` is too old for the generated makefile | Use `ccs/utils/bin/gmake -B all` from CCStudio | Build finishes |
| `Claude requested permissions to use mcp__ccs-project__changeSysConfigVersion, but you haven't granted it yet.` | A headless run treats the "ask" list as denied | Leave CCStudio's `.claude/settings.local.json` out of the run, or run the skill interactively and approve | The step runs |
| `fatal error: 'Print.h' file not found` (Arduino_GFX) | Only old Arduino cores ship that header | Add ArduinoCore-API's `api/deprecated/` and `api/deprecated-avr-comp/` to the include path | Sketch builds |
| `stack_free=0` in the LVGL stats line | A 2 kB stack is too small | Use 6 kB; the measured peak was 3.9 kB | `stack_free` stays above 0 |
| `FRL-E032 programming did not verify` on a new image | OpenOCD's own verify (CRC routine) timed out on this board while the flash was exact: 4 of 5 new images on 2026-12-11 (`portability/shim/stm32hal_on_mspm0/logs/mspm0g3507/native-path-2026-12-11b/`) | Run `frl verify-image` with the same image; `frl` now does one read-only compare from a fresh halt and passes only on an exact match | `verify-image` says exact |
| `FRL-E099 FAILED: RuntimeError: target halted` at the end of `frl restore`, with `error executing cortex_m crc algorithm` and `Verify Failed` above it | OpenOCD's own verify (CRC routine) failed after the write; the flash was restored and a second backup was identical (`tools/frl/logs/2026-12-13-faults/g3507-restore-verify-trap-recorded.txt`) | `frl restore` now lets its read-back compare decide after such a failure; if you still see it, run `frl backup` and compare the sha256 with the saved one | `OK: restored and read back`; not reproduced since (four restores, `tools/frl/logs/2026-12-13-faults/g3507-restore-cycle-4.txt`), so the new path was tested on the recorded OpenOCD text only |
| A GPIO test reads PA0 low right after setting it high | PA0 is open drain and LED1 is its only pull-up, so the level rises after the read (`portability/shim/stm32hal_on_mspm0/logs/mspm0g3507/native-path-2026-12-11/`) | Wait 1 ms before reading the pad | Read matches the write |
| A PWM pad reads flat (always 0) through the GPIO data-in while a timer drives it | The data-in does not follow a timer-driven pad on this chip; the output is reaching the pad (`portability/shim/stm32hal_on_mspm0/logs/mspm0g3507/pwm-pad-2026-12-11/`) | Measure it through a spare capture channel of the same timer; use a scope for the voltage | Capture shows the asked frequency and duty |
| `error executing cortex_m crc algorithm`, then `Verify Failed`, with the CPU left halted | The OpenOCD MSPM0 target file puts its work area at 0x20000000; SRAM is at 0x20200000 | Add `-c "set WORKAREABASE 0x20200000"` before the target file | Exit 1 then exit 0, 3 of 3 each (`docs/research/forum-queue/evidence/2026-12-31-platformio-mspm0/how.md`) |
| `clock()` differs by 10,000 between a GCC and a TI Arm Clang build of the Arduino layer | GCC's library has `CLOCKS_PER_SEC` 100, the TI build 1,000,000 | Use `micros()` or divide by `CLOCKS_PER_SEC` | `docs/research/forum-queue/evidence/2026-12-31-platformio-mspm0/how.md` |

Traps shared with other boards: TRAPS.md.

## What fits and what does not

| Program | Result | Source |
|---|---|---|
| Zephyr blinky | 11.7 kB flash, 3.9 kB RAM | `data/results/mspm0g3507.csv` |
| LVGL demo, trimmed | 125.4 kB of 128 kB flash at 32 MHz; 25.1 kB RAM (12 kB heap, 6 kB stack, 6.2 kB draw buffer) | `mspm0g3507/FAQ.md` |
| Same LVGL demo with a second font | 146.7 kB: does not fit | `mspm0g3507/FAQ.md` |
| Arduino_GFX screen sketch | 75.6 kB | `mspm0g3507/FAQ.md` |
| Code from outside flash | not possible: the data sheet lists no external memory bus | `mspm0g3507/FAQ.md` |

## Traps

1. **SysConfig stays at 32 MHz when you ask for 80.** A leftover `SYSCTL.forceDefaultClkConfig` is accepted without a warning. Remove it, use the clock tree, and read `CPUCLK_FREQ` in `ti_msp_dl_config.h` (`mspm0g3507/FAQ.md`).
2. **A ported button never fires.** S1 is active-high; ST's active-low setup (pull-up, falling edge) cannot trigger. Use pull-down and rising edge (`mspm0g3507/FAQ.md`).
3. **PWM on PA10 and the serial port collide.** PA10 is also the USB-serial transmit pin (`mspm0g3507/FAQ.md`).
4. **`DL_SPI_setDataSize` does nothing and returns no error while SPI is enabled.** Disable SPI, set the size, enable it. SPI above 16 MHz needs the high-speed pins PA9, PA12 to PA14 and PA19 (`mspm0g3507/FAQ.md`).
5. **The touch chip never answers on the I2C1 block.** Software I2C on the same pins got correct registers every time. Switch the pins to plain GPIO first, or the ID reads 0 (`mspm0g3507/FAQ.md`).
6. **A float FOC or PID loop cannot hold 50 or 100 kHz.** Float FOC tops out at 4.26 kHz, 70.80 kHz with IQmath on MATHACL; Q15 PID held 190.9 kHz (`mspm0g3507/FAQ.md`).
7. **TIMG12 compare fires only on equality.** A timer driver that sets a target already passed must raise the event itself (`ports/klipper-mspm0/board/src-mspm0/timer.c`).
8. **OPA gain changes need a full re-initialisation.** Gain or N-mux written in place rails the output; disable, `DL_OPA_init`, enable, wait 25 us (`ports/lockin-mspm0g3507/logs/opa-inplace-vs-reinit.txt`).
9. **Turn the op amp's rail-to-rail input on before the op amp, or the OPA1 buffer gain falls above a peak of about 3,300 codes.** Set `advRRI = true` in SysConfig or call `DL_OPA_enableRailToRailInput` before `DL_OPA_enable`; the gain then holds 0.9976 to 0.9979 up to a 2,000-code swing (`ports/scope-mspm0g3507/logs/opa-summary.txt`). With it off, a 1,500-code swing about mid scale read 0.982 of nominal and, at 10 kHz and above, shifted phase by -0.27 degree; 1,250 codes read 0.9973 with no shift (`ports/lockin-mspm0g3507/logs/summary.txt`, section B).
10. **The window must hold whole reference cycles.** 10.25 cycles in 500 samples: amplitude 0.7 percent low, phase -0.8 degree (`ports/lockin-mspm0g3507/logs/host-test.txt`).
11. **A passing frequency check is not a clean signal.** Rates above 1 Msps pass on fitted frequency with a sine-fit residual of 72 to 118 counts, and fail with 184 to 689, against 2.3 to 17.4 below 1 Msps (`ports/scope-mspm0g3507/README.md`, "Odd numbers").
12. **Zephyr's flash write does not check that the cell is erased.** A different pattern written onto a programmed word returns 0 and the word reads all zero bits; erase the sector first. Cause: driver does not check the cell (`ports/zephyr-mspm0-flash-driver/logs/g3507/boundary.txt`, `ports/zephyr-mspm0-flash-driver/logs/g3507/second-way-openocd-read.txt`). The same rewrite can leave a double-bit ECC error (6 of 18 trials, by address and data; measured with DriverLib calls, not Zephyr): the next CPU read then raises an NMI as booted (`docs/research/forum-queue/evidence/2026-12-31-libxr-250/logs/ded-pr.txt`, `docs/research/forum-queue/evidence/2026-12-31-libxr-250/logs/ded2-pr.txt`).
13. **Zephyr code partition.** Pull request 91500's board files choose the MCUboot slot at 0x8000 as the code partition; the runs here drop it with `ports/zephyr-mspm0-flash-driver/overlays/nocode.overlay`.
14. **TIMG12 has no prescaler.** A RIOT timer speed is the bus clock over the timer's divider, so 32, 16, 8 or 4 MHz at the 32 MHz boot clock; the RIOT port runs 4 MHz (`ports/riot-mspm0/board/cpu-mspm0/periph/timer.c`, `ports/riot-mspm0/board/boards-lp-mspm0g3507/include/periph_conf.h`).
15. **RAM reads as zeros after a run when OpenOCD connects with its stock target file.** `target/ti_mspm0.cfg` resets the chip on connect (its `examine-start` event). To read results from RAM, add `-c "mspm0x.cpu configure -event examine-start {}"` after `-f target/ti_mspm0.cfg` and before `-c init` (`ports/lin-gap-irq-g3507/README.md`, xPack OpenOCD 0.12.0-7, 2026-12-29).

## What ran here

- Blink changed and rebuilt: 2 min 29 s from board plug-in, tools installed (`data/results/mspm0g3507.csv`).
- CoreMark 183.61 per second at -O3 and 80 MHz (2.30 per MHz); 78.82 at 32 MHz (`data/results/mspm0g3507.csv`).
- Sine and cosine in 116 cycles with MATHACL against about 9,900 in software (`mspm0g3507/mcu-bench/README.md`).
- Embench-IoT: 18 of 19 pass; AES 20.3 times and CRC 13.5 times faster than software (`data/results/mspm0g3507.csv`).
- SDK sweep: 222 of 270 examples build; 213 ran, none crashed (`data/results/mspm0g3507.csv`).
- Waveshare 3.5 inch touch display and LVGL: 12 wires, full-screen fill 168 ms at 16 MHz SPI with the CPU at 32 MHz (`mspm0g3507/display-test/README.md`).
- IOMUX_ERR_02 (IOMUX reads may be wrong above 40 MHz) did not show on this unit (die revision not read) at 80 MHz in 125.2 million reads of PINCM1 to PINCM60, plain, back to back, with `ldm`, with the UART busy and right after a clock switch; the errata's workarounds stay the safe choice (`ports/iomux-err02-g3507/logs/summary.txt`).
- `ldm` loads registers in number order, so inline assembly that names the four outputs must pin them to r0 to r3 (`register ... __asm("r0")`), or the values land in the wrong variables (`ports/iomux-err02-g3507/board/main.c`).
- A LIN compare-match interrupt (`LINCTL` 0x43, `LINC0` 6598) fires about 609.5 times a second (SysTick time; 614 to 618 on host time) on an idle line in UART internal loopback, no wire, until the handler masks it; a match-then-mask handler re-armed by receive took it to 1 in 5 s in the same loopback (`ports/lin-gap-irq-g3507/logs/run-80mhz-2.txt`).
- Klipper runs on the LP-MSPM0G3507 through a new `src/mspm0` (UART0 at 250000 baud, TIMG12 as the scheduler timer, GPIO); `console.py` lists 88 commands and `klippy.py` reaches ready, 23 of 23 checks in each of 3 runs (`ports/klipper-mspm0/logs/runs-stdout.txt`).
- Klipper's step rate benchmark passes down to 55 ticks of the 32 MHz clock for one stepper and 233 for three (`ports/klipper-mspm0/logs/bench.txt`).
- A fixed-point lock-in over the chip's own DAC, OPA1 and ADC1, no wire: gain 0.9979 (1 kHz, swing 1,000), run-mean phase within 0.0014 degree (0.5 to 5 kHz, swing 1,500), noise floor 0.066 count, 330 to 399 cycles per 50 kHz sample at 80 MHz (`ports/lockin-mspm0g3507/logs/summary.txt`). Sine plus cosine: 126 cycles from a table, 99 with MATHACL (`ports/lockin-mspm0g3507/logs/trig-timing.txt`).
- RIOT 2026.10 runs on the LP-MSPM0G3507 with a new `cpu/mspm0` and `boards/lp-mspm0g3507`: 44 of 44 checks in each of 3 runs, and a thread switch of 270 cycles at the 32 MHz boot clock (`ports/riot-mspm0/logs/summary-tests.txt`, `ports/riot-mspm0/logs/summary-yield.txt`).
- Not run: sleep current (no meter), FreeRTOS, FFT. Dhrystone was left out on purpose (`data/results/mspm0g3507.csv`).
- One 9-axis update of the Fusion 1.3.4 attitude library takes 19.8k cycles at `-Os`, 248 us at 80 MHz; a 6-axis update takes 12.7k (`ports/sensor-fusion-bench/logs/board-mspm0g3507-summary.txt`).
- Ascon-AEAD128 reference C: 149.2k cycles to encrypt 1,024 bytes at `-O2`, 80 MHz, about a third of tiny-AES-c's CBC cost per byte (`ports/ascon/logs/run-mspm0g3507-O2-1.txt`).

## Check a blink without looking

After a flash, prove the LED pin is toggling through the debugger: `python3 tools/check/blink.py --board mspm0g3507 --probe <your probe serial>` from the repository root (xPack OpenOCD; it reads the GPIO registers for 3 s and never writes). PASS means an LED pin enabled as an output changed state; its pins come from TI's blink example for this board; it has not run on this board. A camera over the bench is optional; this is the check to paste into a report.

<!-- ports:start (tools/render_ports.py) -->
## Ports that ran here

Code written for other chips and tools, brought to this board. The files to copy, the command and what you see for each are in `docs/ports.md`; the method and a prompt to port your own are there too. Works ran and did what it should; Runs in part names the part that ran.

| Port | Status | Result | Evidence |
|---|---|---|---|
| 2048 and Minesweeper on the LP-MSPM0G3519 with a 3.5 inch touch display (also built for the LP-MSPM0G3507 and LP-MSPM33C321A) | Works | 2048 and Minesweeper run on the LP-MSPM0G3519 with a 3.5 inch touch display. The same source builds for the LP-MSPM0G3507 (10.8 kB of flash) and, with a stub screen, for the LP-MSPM33C321A (8.1 kB). | `ports/touch-games/README.md` |
| Arduino board packages for the LP-MSPM0G3507 and LP-EM-CC2340R5 on TI's own drivers | Works | Two board packages build Blink, SerialEcho and the ApiCheck self-test with arduino-cli and TI Arm Clang; Blink, Serial, SPI internal loopback, EEPROM and the time calls ran on both boards. 24 of 25 popular libraries compile on the MSPM0 core and 23 on the CC2340R5 core, builds only. | `ports/arduino-core-ti/README.md` |
| Arduino display libraries on the LP-MSPM0G3507, and the core layer on the LP-MSPM0G5187 | Works | Arduino_GFX's graphics test draws on an ST7796S screen on the LP-MSPM0G3507, through a 649-line Arduino API layer under the unmodified libraries. | `portability/arduino/README.md` |
| BitNetMCU handwriting AI on MSPM0 | Works | BitNetMCU handwriting models read all 10 test digits right on the LP-MSPM0G3507 and LP-MSPM0L1306, the same answers as on a Mac. | `ports/bitnetmcu/README.md` |
| CANopenNode on the LP-MSPM0G3507 | Works | CANopenNode v4.1 runs on the LP-MSPM0G3507's CAN FD controller in internal loopback: the LP-MSPM0G3519 port's driver and host script pass 21 of 21 checks in each of 3 runs from a 31.5 kB image, with an SDO round trip of 0.80 ms. | `ports/canopennode-g3507/README.md` |
| Digital lock-in library with an internal loopback self-test on the LP-MSPM0G3507 | Works | A portable fixed-point lock-in (44 of 44 host checks) reads the chip's own DAC through OPA1 and ADC1 with no wire: gain 0.9979 at 1 kHz and swing 1,000 on the op amp path; run-mean phase within 0.0014 degree at 0.5 kHz to 5 kHz and swing 1,500 (gain 0.982 to 0.984 there); noise floor 0.066 count (53 microvolts at an assumed 3.3 V); OPA gain steps within 0.5 percent of 2. One chip and one clock: a self-test, not accuracy. | `ports/lockin-mspm0g3507/README.md` |
| FastLED 3.10.9 on the LP-MSPM0G3507 | Works | FastLED 3.10.9's four stock examples build unchanged for the LP-MSPM0G3507 (13.4 to 20.0 kB flash, 8.1 to 8.6 kB RAM), and pixel buffers, packed frames and bit streams match a Mac build in 500 of 500 shows for every effect in 3 of 3 runs; a 100-pixel show takes 3.57 ms (280 a second). | `ports/fastled/README.md` |
| Five STM32CubeG0 examples through TI's migration skill on the LP-MSPM0G3507: 3 ran as written, 2 after fixes | Works | TI's migration skill (a tool inside CCStudio that rewrites ST code for a TI chip) moved five STM32CubeG0 examples to the LP-MSPM0G3507: 3 ran as written, 2 after fixes. | `mspm0g3507/stm32-port-eval/README.md` |
| IOMUX_ERR_02 read test on the LP-MSPM0G3507 | Works | TI's errata document SLAZ742H (advisory IOMUX_ERR_02) says IOMUX register reads may go wrong above 40 MHz CPU clock; 125.2 million reads at 80 MHz on one LP-MSPM0G3507 gave 0 wrong values, as did 120.6 million at 32 MHz, and a second program gave 0 wrong in 72 million reads mixed with writes at 80 MHz, so the erratum did not show on this unit (die revision C). This does not show the erratum is absent. | `ports/iomux-err02-g3507/README.md` |
| Klipper firmware on the LP-MSPM0G3507 | Works | Klipper's printer firmware runs on the LP-MSPM0G3507 with a new src/mspm0: klippy reaches ready over the 250000 baud debug-probe serial port, 23 of 23 checks pass in each of 3 runs including 300 s with no timer or communication error, and the step rate benchmark reaches 582K steps/s on one stepper (55 ticks of 32 MHz) and 412K on three. | `ports/klipper-mspm0/README.md` |
| LIN compare interrupt on an idle line, LP-MSPM0G3507 | Works | libxr issue 366 reproduced on the LP-MSPM0G3507: with UART0's LIN counter set to clear on a falling edge and compare at 6598, the match interrupt fired 3,047 to 3,048 times in 5 s (about 609.5 a second on SysTick time, 614 to 618 on host time) on an idle line in UART internal loopback, no wire; masking it after one match and unmasking on receive cut it to 1 in 5 s. | `ports/lin-gap-irq-g3507/README.md` |
| MicroPython 1.29.0 on the LP-MSPM0G3519, LP-MSPM0G3507 and LP-MSPM0G5187 | Works | A new MicroPython port boots on the LP-MSPM0G3519 with the MicroPython banner and drives a 3.5 inch touch screen from Python. | `ports/micropython/README.md` |
| minmea GPS sentence parser on MSPM0 | Works | minmea, an NMEA GPS parser, runs on the LP-MSPM0G3519 with its files unchanged and a 21-line shim for one missing call. | `ports/minmea/README.md` |
| MSPM0 examples moved up and down the family | Works | MSPM0 examples move between family members with only the SysConfig device changed (SysConfig is TI's pin and peripheral setup tool): all 133 images that built and write nothing outside main flash and SRAM ran on the LP-MSPM0L1306. | `portability/README.md` |
| nanoMODBUS Modbus RTU server on the LP-MSPM0G3507 | Works | nanoMODBUS, a Modbus RTU library, runs as a server on the LP-MSPM0G3507 over the USB serial port: a Mac with pymodbus passes 22 of 22 checks. | `ports/nanomodbus/README.md` |
| Oscilloscope library with a no-wire DAC self-test on the LP-MSPM0G3507 | Works | A small scope library (816 of 816 host checks) captures ADC1 by DMA with a pre-trigger window and sends CRC-checked frames over the USB serial port. Timer-paced 12-bit capture passed a sine-frequency check at 2.5 Msps in 3 of 3 runs (3.2 to 4.0 Msps in some); 2.0 Msps at 10 and 8 bits; ENOB median 7.7 to 8.9 bits at 500 ksps. The sine-fit residual jumps above 1 Msps, cause Unknown. One channel; self-loop only. | `ports/scope-mspm0g3507/README.md` |
| Peanut-GB Game Boy emulator on MSPM0 and MSPM33 | Works | Peanut-GB plays Tobu Tobu Girl on the LP-MSPM33C321A with the Educational BoosterPack screen at the console's own speed. | `ports/peanut-gb/README.md` |
| ST's STM32 HAL on TI boards through one porting layer: MSPM0, MSPM33 and the layer's other targets | Works | ST's HAL and LL calls run on six more TI boards through one layer: ST's own example programs ran with no source line changed on the LP-MSPM0G3519, G5187, L2228, L1306, C1104 and LP-MSPM33C321A, each board's self-test passes in 3 logs and again on the merged layer (23, 36, 23, 15, 14 and 15 checks). | `portability/shim/stm32hal_on_mspm0/README.md` |
| TI's MSPM0 DriverLib examples built and run with GCC | Works | TI's MSPM0 DriverLib examples build and run with GCC from a terminal: all 224 no-RTOS examples with a GCC makefile built unchanged. | `portability/toolchains/gcc-mspm0/README.md` |
| uLisp Lisp interpreter on the LP-MSPM0G5187, LP-MSPM0G3507, LP-MSPM0G3519, LP-EM-CC2340R5, LP-EM-CC2755P10, LP-EM-CC35X1, LP-MSPM33C321A, LP-AM243 and LAUNCHXL-F2800137 | Works | uLisp, an Arduino sketch, gives a Lisp prompt on the serial port of the LP-MSPM0G5187, LP-EM-CC2340R5 and LP-EM-CC2755P10: 19 of 19 REPL (type-and-run loop) checks pass on each. | `ports/ulisp/README.md` |
| wasm3 (WebAssembly interpreter) on the LP-MSPM0G3519, LP-MSPM0G3507 and LP-MSPM33C321A | Works | wasm3 runs a WebAssembly module on the LP-MSPM0G3519 and prints PASS on the serial line. | `ports/wasm3/README.md` |
| Zephyr's proposed MSPM0 flash driver, tested on four LaunchPad kits | Works | The flash driver of open Zephyr pull request 91500 erases, writes and reads correctly on the LP-MSPM0G3507, LP-MSPM0L2228 and LP-MSPM0L1306, and the MSPM33 commits of pull request 127578 do the same on the LP-MSPM33C321A, each over 3 resets. On all four, writing a different pattern onto a word that already holds data returns 0 and leaves the word at all zero bits; the driver does not check for an erased word, so erase the sector first. | `ports/zephyr-mspm0-flash-driver/README.md` |
| Arm Mbed API (DigitalOut, InterruptIn, AnalogIn, PwmOut, Ticker, Timeout, Timer, BufferedSerial) on the LP-MSPM0G3507 through a thin layer | Runs in part | A header and one C++ file answer the classic Mbed API with MSPM0 DriverLib; 13 of Arm's own Mbed example programs build for the board with 0 of 354 lines changed and all 13 ran on it. | `portability/shim/mbed_on_mspm0/README.md` |
| BoosterPack drivers (Educational MKII, Sharp128, Audio, Sensors MKII, NPU DSP) on LaunchPad kits of other families | Runs in part | Portable C cores for BoosterPacks ran: the Educational pack on the LP-MSPM0L1306 and LP-MSPM33C321A, the Sharp128 panel on the LP-MSPM0C1104, the Audio pack on the LP-AM13E230 and the Sensors pack on the LP-MSPM0G5187. The Educational, Sharp128 and Audio builds also build for the LP-MSPM0G3519, and the Educational and Sharp128 builds for the LP-MSPM0G3507. | `portability/boosterpacks/edumkii/RUN-LOG.md` |
| Holiday light show engine and the front-door light box: one plain-C engine on the LP-MSPM0G3507, the LP-MSPM33C321A with a sub-1 GHz radio pack, and (built only) the LP-EM-CC35X1 | Runs in part | Twenty-five light modes and a schedule wrapper in plain C, a WS2812 and WS2811 driver on SPI, a signed sub-1 GHz command link and a Python hub for Home Assistant. It runs 100 pixels of a 12 V string on an LP-MSPM0G3507 and at a front door on an LP-MSPM33C321A; a WLED-compatible JSON API plus DDP builds for the LP-EM-CC35X1 and has not run. | `portability/holiday-lights/README.md` |
| MSP432 DriverLib calls (GPIO, CS, Timer_A, Timer32, UART, ADC14, SysTick, Interrupt) on the LP-MSPM0G3507 through a thin shim and a lookup table | Runs in part | A header and one C file answer TI's MSP432P4 DriverLib calls, with their MAP_ and ROM_ forms, with MSPM0 DriverLib; eight of TI's own MSP432P401R examples build for the board with 0 of 876 lines changed and all eight ran on it. | `docs/porting/msp432-tiva.md` |
| MSPM0 code on the CC2340R5 and CC1354P10 radio chips | Runs in part | MSPM0 driver examples build for the CC2340R5 with a 47-line shim, the first 5 ran with the same pin states as TI's own build, and 4 of 4 ran on the CC1354P10. | `portability/README.md` |
| NXP MCUXpresso SDK driver calls (fsl_gpio, fsl_lpuart, fsl_lpspi, fsl_lpi2c) on the LP-MSPM0G3507 through a thin shim and a lookup table | Runs in part | A header and one C file answer NXP's GPIO, LPUART, LPSPI and LPI2C driver calls with MSPM0 DriverLib; six of NXP's own SDK examples build for the board with 0 of 922 lines changed, and each of the six prints on the board the text its check looks for (two of those checks see a start banner or a no-sensor message, not the full function). | `docs/porting/nxp-mcuxpresso.md` |
| One app, three ways: DriverLib, TI Drivers and Zephyr | Runs in part | The same 81-line app builds three ways on the LP-MSPM0L1306, and the DriverLib and Zephyr builds ran with the same readings. It builds on the LP-MSPM0G3507 too. | `portability/three-ways/README.md` |
| Renesas FSP driver calls (R_IOPORT, R_SCI_UART, R_SCI_SPI, R_IIC_MASTER, R_GPT) on the LP-MSPM0G3507 through a thin shim and a lookup table | Runs in part | A header and one C file answer Renesas FSP's IOPORT, SCI UART, SCI SPI, SPI, IIC master and GPT calls with MSPM0 DriverLib; three of Renesas's own RA example projects build for the board with 0 of 1,433 lines changed, and each of the three prints on the board the text its check looks for (the SPI and I2C examples have no sensor, so their checks see the banner and the example's own sensor-error line). | `docs/porting/renesas-fsp.md` |
| TivaWare driver calls (SysCtl, GPIO, UART, Timer, Interrupt, SysTick, ADC, PWM) on the LP-MSPM0G3507 through a thin shim and a lookup table | Runs in part | A header and one C file answer TI's TivaWare calls with MSPM0 DriverLib; eight of TI's own EK-TM4C123GXL examples build for the board with 0 of 2,051 lines changed and all eight ran on it. | `docs/porting/msp432-tiva.md` |
<!-- ports:end -->

## Where the evidence lives

Start at `mspm0g3507/FAQ.md` for each problem, then `mspm0g3507/mcu-bench/README.md` for numbers and `data/results/mspm0g3507.csv` for every row. If this file gets something wrong on your board, correct the FAQ first.

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-14. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- TI low-power examples (sysctl_power_policy_sleep_to_standby, timx_timer_mode_pwm_x_trig_stop_restore) cut the debug link (`mspm0g3507/AGENTS.md`, `mspm0l1306/FAQ.md`)
- No debug answer with the probe on USB (XDS110 error -614), cause not known: no image had been written that day. A hub-port power cycle and a reset pulse from the probe did not bring it back (`portability/shim/stm32hal_on_mspm0/test/side_by_side/logs/2026-12-10`, 2026-12-10)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| uhubctl power cycle of the probe's hub port (6 s off) when the XDS110 stops enumerating after a firmware write (the own unit's probe vanished from USB a minute after xdsdfu wrote 3.0.0.43; `uhubctl -l 1-1 -p 3 -a cycle -d 6` brought it back on USB) | remote | proven | `data/results/mspm0g3507.csv`, 2026-11-09 |
| Unplug and replug USB (xdsdfu -e lists the probe again) | hands | proven | `mspm0g3507/AGENTS.md`, date not recorded |

Restore: frl restore <backup folder> --probe <probe serial> (OpenOCD program and verify; if OpenOCD's own verify fails after the write, the read-back compare decides). Regions: main flash; NONMAIN read only. (`data/results/mspm0g3507.csv`, `tools/frl/logs/2026-12-13-faults/g3507-restore-cycle-4.txt`, `ports/lockin-mspm0g3507/logs/backup-restore.txt`)

<!-- recovery:end -->
