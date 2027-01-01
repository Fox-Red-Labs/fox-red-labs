# What should an AI coding assistant know before working on a TI LAUNCHXL-F2800137 or LAUNCHXL-F28P65X LaunchPad development kit?

Short answer: a C2000 byte is 16 bits, so portable Arm code breaks in quiet ways (missing `uint8_t`, wrong checksums, shifts that overflow), and that TI's debug tools on a Mac need a matching probe firmware and a connection file made for the exact chip. This file is the short list. Each item comes from runs on these boards unless it says otherwise.

Terms: [docs/vocab.md](../docs/vocab.md), the [LAUNCHXL-F2800137 FAQ](FAQ.md) and the [LAUNCHXL-F28P65X FAQ](FAQ-f28p65x.md) in the Fox Red Labs repo. In short: the **probe** is the XDS110 debugger built into the board; a **connection file** (`.ccxml`) tells TI's tools which probe and chip to use; the **TMU** is the F2800137's trig and divide hardware; **SysConfig** is TI's tool that writes pin and clock setup code; **C2000Ware** is TI's software kit for C2000 chips; **CoreMark** is a standard CPU speed test; **PIE** is the interrupt controller that routes peripheral lines to the CPU; **CLA** is a second, smaller processor on some C2000 chips. 1 kB = 1,024 bytes. Checked 2026-10-06 (F2800137) and 2026-10-08 (F28P65X) on an Intel Mac, macOS 15.7.9, with CCStudio 21.0.1, C2000 compiler 25.11.1.LTS, C2000Ware 26.02.00.00 LTS, UniFlash 9.6.0 and probe firmware 3.0.0.43, on one board of each.

**How to use it.** Copy this file into the top folder of your own project as `AGENTS.md`. Most coding assistants read that name; for one that reads `CLAUDE.md`, copy it under that name or add the line `@AGENTS.md` to your `CLAUDE.md`. Paths below in backticks starting `c2000-launchpad/` are in the Fox Red Labs repo, where the evidence for each line lives; they are not in your copy, and links in this file only work inside that repo.

## What both boards share

| Part | Fact |
|---|---|
| CPU | C28x core with floating-point unit; `char`, `short` and `int` are all 16 bits and `sizeof` counts 16-bit words (`c2000-launchpad/FAQ.md`) |
| Debugger | XDS110 on the board, USB; the F2800137 is wired for 2-pin cJTAG only (4-pin needs R44 and R45 fitted) (`c2000-launchpad/FAQ.md`) |
| Compiler flags used | `-v28 -ml -mt --float_support=fpu64 --abi=eabi` |

## Start here

Built and checked with CCStudio 21.0.1, C2000 compiler 25.11.1.LTS, SysConfig 1.28.1, C2000Ware 26.02.00.00 LTS, UniFlash 9.6.0 and probe firmware 3.0.0.43. The `tools/` scripts expect CCStudio in `/Applications/ti/ccs2101` and C2000Ware in `/Applications/ti/c2000ware_core_26_02_00_00`; set `TI_ROOT` to the folder that holds them if yours differ (`c2kbuild_f28p65x.sh`; `c2kbuild.sh` reads `C2000WARE` or you edit its top lines). Find the probe serial with `xdsdfu -e` (in CCStudio's `ccs_base/common/uscif/xds110/` folder). Put it in place of serial in `c2000-launchpad/tools/F2800137_<probe serial>.ccxml` (F2800137) or in `c2000-launchpad/tools/F28P650DK9_<probe serial>.ccxml` (F28P65X).

| Step | LAUNCHXL-F2800137 | LAUNCHXL-F28P65X |
|---|---|---|
| Backup | No script. The flash was saved on arrival: 0x20000 words from 0x80000, read twice, identical SHA-256 (`c2000-launchpad/data/flash-as-received.bin`). The scripting call that reads it is `s.memory.saveBinary(0x80000, 0x20000, <file>.bin)` | No tested backup command |
| Build | `cp -R /Applications/ti/c2000ware_core_26_02_00_00/driverlib/f280013x/examples/led /tmp/led_ex1_blinky` then `c2000-launchpad/tools/c2kbuild.sh /tmp/led_ex1_blinky RAM` | `c2000-launchpad/tools/c2kbuild_f28p65x.sh <example folder> RAM` (CPU1 only; finds CCStudio and C2000Ware under `TI_ROOT`, default `/Applications/ti`, or from `C2000WARE`, `CGT` and `SYSCFG`, and says which one is missing) |
| Load and check | `/Applications/ti/ccs2101/ccs/scripting/run.sh c2000-launchpad/tools/c2krun.js /tmp/led_ex1_blinky/build-RAM-Ooff/led_ex1_blinky.out blink` samples GPIO20 eight times | `/Applications/ti/ccs2101/ccs/scripting/run.sh c2000-launchpad/tools/c2krun_f28p65x.js <prog>.out blink` samples GPIO12 (LED4) |
| Keep after power-off | Build with `FLASH` in place of `RAM` and run the same command | Same, with `FLASH` |
| Restore | `run.sh c2000-launchpad/tools/c2kflashback.js <abs>/flash-as-received.bin <abs>/<readback>.bin`, then `run.sh c2000-launchpad/tools/c2krestore.js`. Verified twice | Not tested |

A RAM load is gone at power-off. Separate UniFlash command-line calls each reconnect, so use the scripting runner to watch a running program. The F2800137 blink built in 4.6 s and loaded in 3.9 s; the F28P65X blink was built and seen changed by eye, not timed.

## If you see this

| What you see | Cause | Do this | Check |
|---|---|---|---|
| `error #20: identifier "uint8_t" is undefined` | The C28x cannot address a byte, so TI's `stdint.h` omits `int8_t` and `uint8_t` | Put `typedef unsigned char uint8_t;` before the library's headers | The file compiles |
| `error #145: a value of type "char [772]" cannot be used to initialize an entity of type "const uint8_t [772]"` (u8g2) | C2000Ware's `typedef uint16_t uint8_t;` clears error #20 but breaks the fonts | Use the `unsigned char` typedef, not the `uint16_t` one | The fonts compile |
| `warning #64-D: shift count is too large` | `int` is 16 bits | Write `1UL << n` (`1L << shift` in BitNetMCU) | No warning |
| `ERROR: ee_u16 is not a 16b datatype!` | Unmodified CoreMark assumes bytes | Use this repo's three-change patch; the score is then unofficial | CoreMark validates |
| `unresolved symbols remain` naming `code_start` (F2800137) | A SysConfig-only example's entry branch is not generated | Add `f280013x_codestartbranch.asm`, `--abi=eabi` and every `.c` SysConfig writes | The link succeeds |
| `unresolved symbols remain` naming `TransferRingBuffer_init` | `transfer_ringbuffer.c` is in neither the projectspec nor SysConfig output | Add `utilities/transfer/source/transfer_ringbuffer.c` | The link succeeds |
| `Operation was aborted on 'C28xx_CPU1'` on `lpm_ex3_standbywake_gpio` or `lpm_ex5_haltwake_gpio` | The chip is asleep and cannot be halted | Press the wake-up button or reset | The debugger reconnects |
| `(Error -261 @ 0x0) Invalid response was received from the XDS110.` | Seen once under heavy Mac load | Retry the load | The same image loads |
| `frl backup --board f2800137` stops with `FRL-E006 ... Module Closed`, or with `FRL-E002` when several probes are on USB | The debug server closed the session as it opened (seen once); with several probes frl never picks by order | Run it again; add `--probe <probe serial>`; `frl` now repeats a read-only call once on `Module Closed` and its `next` line names the probe the last backup used | `OK: backed up`, read twice identical (`tools/frl/logs/2026-12-13-faults/f2800137-backup-probe.txt`); the retry was not exercised on the board, only against a faked answer |
| `There are not enough resources available` | The profile clock and a hardware breakpoint share debug hardware | Time with a CPU timer instead | The cycle count prints |
| `fatal error: cannot open source file "inc/stw_dataTypes.h"` | A ported F280015x MCAN example; the F2800137 has no MCAN | Do not port it | Not applicable |
| `cannot set '$assign' to 'EPWM2'`, `'GPIO25'`, `'GPIO30'` or `cannot set 'ecapBase' to 'ECAP3_BASE'` | The F2800137 lacks those parts | Pick pins and modules this chip has | SysConfig accepts it |
| `invalid attribute for "struct TRX_Phy_s"` with `uint8_t` undefined (TI CC1407P host driver) | `__attribute__((__packed__))` written directly in TRX.h; no 8-bit type | `--preinclude` `portability/cc1407p-host/c28x/c28x_compat.h`; it builds, but the message bytes are still wrong on a 16-bit char (run 2026-10-24: 9 units sent against 10 bytes), so add a field-by-field packer | 12 of 12 files compile; CRC-16 of `123456789` is 0x29B1 |
| The CC1407P host driver sends different bytes than on Arm, or `LRF_*_byteCount` is half what you expect | Structs and bit-fields laid over the SPI buffer assume 8-bit bytes; `sizeof` counts 16-bit words | Use the field-by-field packer `portability/cc1407p-host/wire/trx_wire.c` (run 2026-10-25: 17 of 17 cases equal, 315 octets, same digest as a Mac) | The stream digest DC1DF5B1 matches |
| `error: invalid redeclaration of type name "uint8_t"` when preincluding a `uint8_t` typedef into a file that includes driverlib | `driverlib/inc/hw_types.h` already defines `uint8_t` | Preinclude only the files that do not include driverlib (`portability/three-ways/c2000/build.sh`, run 2026-10-25) | The file compiles |
| `error: invalid storage class for a template declaration`, `copy constructor ... may not have a parameter of type`, or `invalid compiler option --c++14 (ignored)` | cl2000 25.11.1.LTS compiles C++03 only: no rvalue references, trailing return types or `auto` | Write C++03 or C; do not take C++11 libraries such as ArduinoCore-API (run 2026-11-09, `c2000-launchpad/bench/arduino/`) | The file compiles |
| `declaration` errors such as `type name is not allowed` on `for (int i = 0; ...)` | cl2000 defaults to C89 | Add `--c11` (run 2026-11-09, MicroPython `py/`, `c2000-launchpad/bench/micropython/`) | The file compiles |
| `ScriptingTimeoutError` in `loadProgram` on an image of about 70,000 words | Writing a large `.out` to flash through CCStudio scripting stalled at 120 s and at 15 min; a 256 kB binary through `c2kflashback.js` takes about a minute (run 2026-11-09, `c2000-launchpad/bench/ulisp/flash-attempts.txt`) | Do not retry the same call; write a raw binary with `loadBinaryProgram` (`ports/ulisp/boards/f2800137/mkraw.sh` builds it from the `.out` with `hex2000 --ti_txt`; about 19 s, run 2026-11-09), and restore from the backup | `verifyBinaryProgram: ok` |
| uLisp (or any 32-bit-`int` code) runs but prints garbage numbers, returns empty strings or gives wrong answers, and the stack-and-heap sizes look half-size | `int` is 16 bits (and `sizeof` counts 16-bit words), so integers, shifts into the top bytes and packed-string or radix-40 arithmetic wrap at 16 bits with no warning | Widen the `int`s to `long`, cast before `<< 16` and `<< 24`, and replace `sizeof` of a 4-byte word by 4 (`ports/ulisp/boards/f2800137/build.sh`, run 2026-11-09, `c2000-launchpad/bench/ulisp/repl-check-first-image.txt`) | 19 of 19 REPL checks pass |
| A flash image written from the linked `.out` never starts, or the REPL is silent | The codestart branch was placed at 0x0 instead of the flash entry at 0x80000, or `.TI.ramfunc` code was not copied to RAM before `Device_init` | Put `BEGIN` at 0x80000 in the linker file and `memcpy` `RamfuncsLoadStart` to `RamfuncsRunStart` first thing in `main` (run 2026-11-09) | The banner `uLisp 4.9a` prints after a reset |
| `8888808888` for every digit (BitNetMCU), or a wrong tiny-AES-c ciphertext | Code assumes a byte wraps at 256 | Write the test digits as signed decimals; mask `xtime()` with `& 0xFF` | Digits differ; FIPS-197 C.1 passes |

Traps shared with other boards: TRAPS.md.

## Traps on both boards

1. **Check a ported constant against this chip's own header.** Interrupt macros keep their names across chips and change their values (see the F28P65X section).
2. **Check an image's map for sections outside RAM and main flash before loading it.** `dcsm/dcsm_security_tool` puts data in the one-time-programmable security area at 0x78000 and was skipped (`c2000-launchpad/FAQ.md`).

## LAUNCHXL-F2800137

| Part | Fact |
|---|---|
| Chip | TMS320F2800137, 120 MHz, 256 kB flash, 36 kB RAM, TMU, two 12-bit ADCs, 14 PWM channels, CAN (classic DCAN, no CAN FD), no LIN port, two eCAP modules (`c2000-launchpad/README.md`, `c2000-launchpad/FAQ.md`) |
| LED | TI's blink toggles GPIO20 (`c2000-launchpad/README.md`) |
| Crystal | Y2 on X1 and X2; 20 MHz is assumed by TI's `device.h`, not measured |
| Not on the chip | No AES hardware, no FreeRTOS in C2000Ware's public copy for this chip |

- **TMU.** Add `--tmu_support=tmu0 --fp_mode=relaxed`; sine takes 8 cycles per loop iteration against 82 without (`data/results/f2800137.csv`).
- **Editor support on a Mac.** `ports/clangd-c2000` writes compile_commands.json and a shim header; 18 of 23 C28x source files parse with 0 errors in host clang (`ports/clangd-c2000/logs/check-shim-run1.txt`; 11 of 23 without the shim, `ports/clangd-c2000/logs/check-noshim.txt`) and clangd `--check` gives 0 errors on 3 of 3 (`ports/clangd-c2000/logs/clangd-check-cmac-c2000.txt`, `ports/clangd-c2000/logs/clangd-check-bode-c2000.txt`, `ports/clangd-c2000/logs/clangd-check-nanomodbus-c2000.txt`). Host `char` is 8 bits, so char-size findings are unreliable (**Tool or docs**).
- **Flash is 10 to 22% slower than RAM** at 120 MHz (2 wait states) (`c2000-launchpad/FAQ.md`).
- **TI's DCC examples** report fail as shipped; build with `--define=USE_PLL_SRC_XTAL` (ex1, ex2, ex4 also `--define=CPU_FRQ_100MHZ`) or add `dcc1.fclk1 = 100;` (ex3 syscfg).
- **Read chip identity** from PARTIDH 0x5D00A and REVID 0x5D00C: the chip here read `0x06FF0500` and revision B (`c2000-launchpad/FAQ.md`).

## LAUNCHXL-F28P65X

| Part | Fact |
|---|---|
| Chip | TMS320F28P650DK9, dual-core C28x at 200 MHz, 1.28 MB flash, 248 kB RAM, one CLA per CPU |
| LED | LED4 on GPIO12 (`data/results/f28p65x.csv`) |
| Not on the chip | No radio, no camera interface, no video block |

- **Ported interrupt test never fires.** `INT_FREERTOS` is PIE group 12 line 12 here (`0x00DB0C0CU`, low byte line, next byte group), line 6 on the F2800137. No compiler error (`c2000-launchpad/FAQ-f28p65x.md`).
- **Only CPU1 and C28x-only builds were run.** CPU2 and the CLA are untouched.

## What ran here

- F2800137, blink: 4.6 s build, 3.9 s RAM load (`c2000-launchpad/FAQ.md`). `python3 tools/frl/frl.py run --board f2800137 --probe <serial>` did backup, build, flash and a pin-timed LED check in 58 s on a powered board, and `frl restore <backup folder>` read back identical (`data/results/f2800137.csv`, `time_to_blink`).
- F2800137, print a message: `python3 tools/frl/frl.py run --board f2800137 --recipe print-message --probe <serial> --message "Hello"` copies TI's `launchxl_f2800137` demo, replaces its logo and ADC readout with `> <message> <count>` once a second, builds, writes main flash and reads the probe's first serial port at 115200: three runs of 67 to 73 s, flash write 11.2 to 14.0 s, restore read back identical (`data/results/f2800137.csv`, `message_flash_repeat`). The route's console port is `/dev/cu.usbmodem<serial>1`.
- F2800137, building-block tests on driverlib, no wires: 114 cases in 12 blocks pass in 3 of 3 runs; four were also run against a broken call and failed (`c2000-launchpad/bench/driver-tests/README.md`, `data/results/f2800137.csv` variants `c2000-driverlib-*`, run 2026-11-13).
- **ePWM clock is SYSCLK.** One tick at divide-by-1 is one 120 MHz count; TBPRD is 16 bits, so 1 kHz needs divide-by-2. The dead-band counter ticks at the time-base clock, so 100 ticks at divide-by-2 is 200 counts (`logs/pass1/pwm.log`, run 2026-11-13).
- **Compare registers: write after enabling shadow mode.** A value written with shadowing off goes to the active register only; turn shadowing on and the next zero loads the old shadow value (run 2026-11-13).
- **SCI receive FIFO overrun drops the oldest byte** (RXFFOVF set, newest 16 kept), not the newest (`logs/pass1/sci.log`).
- **Flash wait state 0 at 120 MHz sends the chip to the error handler** with ECC on; 1 to 3 read the array correctly at room temperature (`logs/pass1/flash.log`). Run flash tests from RAM.
- **A C28x `|=` on a register is one uninterruptible instruction**, so it cannot lose an interrupt's write; a load, modify and separate store can (`logs/pass1/gpiotimer.log`).
- Open-source STM32 FOC maths (stm32-FOC, MIT): 1 changed line (`LUT_SIZE` 512) plus a `uint8_t` preinclude; the same vectors match the host (`ports/stm32-foc-c2000/logs/c28x.log`, run 2026-11-13).
- F2800137, FOC step with TMU: 194 cycles from RAM, 221 from flash; PWM trigger to new PWM value 2.3 to 2.6 µs (`data/results/f2800137.csv`).
- F2800137, measured Bode plot and live two-signal stream: from `ports/bode-c2000` (loop in a 20 kHz timer interrupt, firmware in RAM, host in Python over the probe serial port); TI's SFRA library is not in the installed C2000Ware 26.02.00.00 (`ports/bode-c2000/logs/sfra-search.txt`).
- F2800137, 115200 baud probe port: 8-byte stream frames run loss-free at 1 per 14 interrupts of a 20 kHz loop (1,428.6 frames a second); 1 per 13 loses 2,075 of 46,026 (`ports/bode-c2000/logs/stream-dec13-summary.txt`).
- F2800137, 20 kHz float loop with TMU sine and cosine: 127 to 167 counts of 6,000 per interrupt at 120 MHz, worst 328 (`ports/bode-c2000/logs/cpu-run1-summary.txt`).
- F2800137, TI's SCI flash kernel (C2000Ware `flash_kernel_ex3_sci_flash_kernel`) builds unchanged and talks on the probe serial port (GPIO28 and GPIO29) at 115200 baud; load it to RAM through the probe, then use `ports/flash-kernel-c2000/host/fkhost.py` (`ports/flash-kernel-c2000/logs/run1-appA-update.txt`). The ROM SCI boot path was not run.
- F2800137, flash kernel: zero RAM 0x0002 to 0x0081 before starting it from the debugger; suspected: its entry skips C initialisation, no run without the fill was made (`ports/flash-kernel-c2000/host/kernel_load.js`).
- F2800137, patched CoreMark: 141.0 per second from flash (1.175 per MHz), 155.3 from RAM; Dhrystone 0.362 DMIPS per MHz from flash (`data/results/f2800137.csv`).
- F2800137, occupancy models 500 to 30k: 1.8 to 65.4 ms plain C from flash, 20 of 20 vectors (`data/results/f2800137.csv`).
- F2800137, TI examples: 139 of 139 build from a terminal (138 from the project files alone; `transfer_ex2` needs `transfer_ringbuffer.c` added). 137 safe images ran with no fault handler (`c2000-launchpad/sweep/RUNS.md`).
- F2800137, software AES-128 and AES-CMAC (RFC 4493) from RAM: 4 of 4 RFC vectors, and the CMAC of 8 kB of main flash equals the Mac's in 3 of 3 loads, one flipped bit changes it; 47.1 ms for 8 kB at the 120 MHz the build selects (not measured; `ports/cmac-c2000/logs/clock-config.txt`). A debugger loads the RAM image and nothing is checked at power-up; this is not reviewed cryptography (no side-channel claim; public test key). Every AES byte sits in a 16-bit word and must be masked to 8 bits (`ports/cmac-c2000/logs/run1.txt`). The chip's DCSM/boot-ROM CMAC path was not run.
- F2800137, unit tests on a build server: `ports/ci-c2000/ci.sh` builds the two Unity suites on the host (117 Tests 77 Failures 3 Ignored; 53 Tests 0 Failures 0 Ignored) and with cl2000 in 3 of 3 runs on a Mac; the GitHub workflow was not run (`ports/ci-c2000/logs/run1.txt`).
- F28P65X, patched CoreMark: 258.86 per second from RAM (1.294 per MHz), 211.79 from flash; SCI loopback clean to 12.5 Mbaud (`data/results/f28p65x.csv`).
- F28P65X, occupancy models: 0.893 ms to 47.9 ms, 20 of 20 vectors; `occ_cnn_30k` did not fit the shared RAM layout and ran from flash (`data/results/f28p65x.csv`).
- F2800137, streaming scope: the probe's serial port runs at 921,600 baud (SCI-A; 937,500 by calculation from the 30 MHz LSPCLK, not read back) with 0 bad CRCs over 60 s runs; a 1-channel 16-bit stream held 39,396 samples a second, the highest rate tried in 3 percent steps (`ports/stream-scope-f2800137/logs/rate-n1-summary.txt`).
- F2800137, streaming scope: a library call that copies 1 to 8 channels out of a 50 kHz interrupt costs 94 to 224 counts at 120 MHz and 11 counts when it only counts a decimation (`ports/stream-scope-f2800137/logs/pretrigger-cost-run1-summary.txt`).
- F2800137, struct layout: keep the struct fields an interrupt uses in the first 64 words; it saved about 6 counts per store call (`ports/stream-scope-f2800137/logs/first-layout/`).
- F2800137, RAM image: a RAM image loaded through the debugger leaves flash untouched; `frl backup` before the first load and after the last run gave the same sha256, and the board runs the RAM image until the next reset, and `frl backup` resets it (`ports/stream-scope-f2800137/logs/readback-after.txt`).

<!-- ports:start (tools/render_ports.py) -->
## Ports that ran here

Code written for other chips and tools, brought to this board. The files to copy, the command and what you see for each are in `docs/ports.md`; the method and a prompt to port your own are there too. Works ran and did what it should; Runs in part names the part that ran.

| Port | Status | Result | Evidence |
|---|---|---|---|
| AES-CMAC image check in software on the LAUNCHXL-F2800137 (16-bit bytes) | Works | Software AES-128 and AES-CMAC (RFC 4493) from RAM on the LAUNCHXL-F2800137: 4 of 4 RFC vectors, and the CMAC of 8 kB of main flash equals a Mac's value in 3 of 3 loads, with one flipped bit changing it as predicted; 47.1 ms for 8 kB at the 120 MHz the build selects (not measured), 4.1k RAM words. A debugger loads the code into RAM and nothing is checked at power-up. The chip's own DCSM/boot-ROM CMAC path was not run (it needs a one-time write). | `ports/cmac-c2000/README.md` |
| An STM32 open-source FOC library's math and PWM calls on the LAUNCHXL-F2800137 | Works | The portable math of an open-source STM32 FOC project (Clarke, Park, space-vector PWM, PI, filter, PLL, observer) builds for the LAUNCHXL-F2800137 with one changed line and one preinclude, and 14 of 16 output lines equal the host's, two sums within 0.06 percent. | `ports/stm32-foc-c2000/README.md` |
| BitNetMCU on a C2000 control chip (LAUNCHXL-F2800137) | Works | BitNetMCU's 64-wide CNN reads all 10 test digits right on the LAUNCHXL-F2800137. | `ports/bitnetmcu/README.md` |
| Bode plot of a simulated control loop and live data stream on the LAUNCHXL-F2800137, plotted on a Mac in Python | Works | The plant is simulated on the chip (no real power stage), so the 0.0001 dB error is digital against digital. A simulated buck converter and PI loop run at 20 kHz on the LAUNCHXL-F2800137; a Python script sweeps 34 frequencies from 10 Hz to 5 kHz in 7 s and draws the Bode plot, matching the exact curve to 0.0001 dB and reading 752.6 Hz crossover, 64.11 degrees phase margin and 9.52 dB gain margin (exact 64.14 degrees, 9.57 dB); a framed stream of two signals runs at 1,428.6 frames a second with 0 of 428,605 frames lost at 2.79 percent of the CPU. TI's SFRA library is not in the installed C2000Ware, so the method is our own code. | `ports/bode-c2000/README.md` |
| C2000 current-loop code on the LP-AM13E230 | Works | The same current-loop step, trigger to new PWM, runs about twice as fast on the LP-AM13E230 as on the LAUNCHXL-F2800137. | `docs/experiments/2026-10-11-current-loop-three-mcus.md` |
| CANopenNode on the LAUNCHXL-F2800137 | Works | CANopenNode runs on the LAUNCHXL-F2800137's classic CAN controller (DCAN) in internal loopback: one 39.8 kB image with a CANopen device and an SDO client passes 23 of 23 self-checks in each of 3 resets, with an SDO round trip of 0.61 ms. | `ports/canopennode-c2000/README.md` |
| ESP32-BLE-Gamepad (a Bluetooth HID gamepad library) on TI, ST and C2000 boards | Works | The ESP32-BLE-Gamepad descriptor and reports match the library's output byte for byte on four boards, and 15 of 15 button changes from the LP-EM-CC2340R5 reached a Mac as gamepad reports. | `docs/experiments/2026-10-19-esp32-ble-gamepad-port-matrix.md` |
| libcanard (Cyphal/CAN) on the LAUNCHXL-F2800137 | Works | libcanard 5.0 runs on the LAUNCHXL-F2800137's classic CAN controller in internal loopback: 47 of 47 self-checks pass in each of 3 resets, with output equal to the Mac's line by line, in a 39.1 kB image. | `ports/libcanard-c2000/README.md` |
| littlefs on the LAUNCHXL-F2800137 | Works | littlefs v2.11.3 runs on the LAUNCHXL-F2800137 on a RAM block device: one 47.2 kB image passes 88 of 88 self-checks in each of 3 resets, survives 120 simulated power cuts, and its dumped image mounts on a Mac with unmodified littlefs. | `ports/littlefs-c2000/README.md` |
| nanoMODBUS (Modbus RTU client and server) on the LAUNCHXL-F2800137 | Works | nanoMODBUS runs as a Modbus RTU server and client in one 23.1 kB image on the LAUNCHXL-F2800137's C28x (16-bit char): 93 of 93 self-checks pass in each of 3 resets, over SCI-B in internal loopback and over an in-memory pipe, with a 10-register read taking 3.018 ms over the UART and 165 us over the pipe. | `ports/nanomodbus-c2000/README.md` |
| nanopb (Protocol Buffers in C) on the LAUNCHXL-F2800137 | Works | nanopb 0.4.9.3 runs on the LAUNCHXL-F2800137's C28x (16-bit char) with no edit to nanopb: 167 of 167 self-checks pass in each of 3 resets, and the encoded bytes equal those of Google's protobuf library for 25 messages, from 64-bit varints to a 592-octet message, in a 28.0 kB image. | `ports/nanopb-c2000/README.md` |
| RT-Thread 5.3.0 on the LAUNCHXL-F2800137 | Works | RT-Thread 5.3.0, kernel and msh shell, runs on the LAUNCHXL-F2800137 at 120 MHz: 56.1 kB of flash and 15.8 kB of RAM, 25 of 25 host checks in each of 5 runs, 1,117 CPU cycles (9.3 us) per thread switch between two equal-priority threads. | `ports/rt-thread-c2000/README.md` |
| Streaming scope for control code on the C28x: capture variables in a 50 kHz interrupt and stream them to a Mac, with the CPU cost measured | Works | A ring-buffer library (1,304 words of code) copies variables out of an interrupt and streams CRC-checked frames over the probe's serial port at 921,600 baud: 1 channel streams 39,396 samples a second for 60 s with nothing lost (the highest rate tried, in 3 percent steps) (2 channels 19,822, 4 channels 8,174, 8 channels 3,694), a counter ramp checked on the Mac shows 0 missing and 0 repeated in every clean run, and the call costs 11 counts when it only counts a decimation and 94 to 224 counts when it stores 1 to 8 channels. Past the limit samples are dropped and counted, never frames. The signals are made in software, so this shows the path and the cost, not an ADC reading. | `ports/stream-scope-f2800137/README.md` |
| uLisp Lisp interpreter on the LP-MSPM0G5187, LP-MSPM0G3507, LP-MSPM0G3519, LP-EM-CC2340R5, LP-EM-CC2755P10, LP-EM-CC35X1, LP-MSPM33C321A, LP-AM243 and LAUNCHXL-F2800137 | Works | uLisp, an Arduino sketch, gives a Lisp prompt on the serial port of the LP-MSPM0G5187, LP-EM-CC2340R5 and LP-EM-CC2755P10: 19 of 19 REPL (type-and-run loop) checks pass on each. | `ports/ulisp/README.md` |
| Unity unit-test framework (v2.7.0) and 16-bit char traps on the LAUNCHXL-F2800137 | Works | Unity v2.7.0 runs its 117-test self-check suite on the LAUNCHXL-F2800137's C28x (16-bit char) with the Mac's result for every test in each of 3 resets, after a 4-hunk patch for its 8-bit assertions; a 53-test suite of 16-bit char traps passes on the chip and the Mac. | `ports/unity-c2000/README.md` |
| CC1407P host driver on the LAUNCHXL-F2800137 | Runs in part | The CC1407P driver files compile for the LAUNCHXL-F2800137 with a compatibility header, and a field-by-field packer gives the same 315 octets as an Arm host. | `docs/experiments/2026-10-25-f2800137-cc1407p-wire-packer.md` |
| F2800137 C28x unit tests on a build server: host build and C2000 compiler build | Runs in part | One script builds the two Unity suites of ports/unity-c2000 on the host and with TI's C2000 compiler and checks the summary lines (117 Tests 77 Failures 3 Ignored; 53 Tests 0 Failures 0 Ignored): 3 of 3 runs pass on a Mac and a wrong expected count prints CI FAILED. The GitHub workflow was not run and the C2000Ware download link is not verified. | `ports/ci-c2000/README.md` |
| Firmware update over the serial port for the LAUNCHXL-F2800137, with TI's flash kernel and a Python host | Runs in part | TI's SCI flash kernel runs unchanged on the LAUNCHXL-F2800137 and a 301-line pyserial host erases, programs, verifies and runs two applications over the probe's serial port, each read back identical (0 of 131,072 words differ); a flipped bit in a chunk is caught by the host. The ROM boot-mode path was not run. | `ports/flash-kernel-c2000/README.md` |
<!-- ports:end -->

## Where the evidence lives

`c2000-launchpad/README.md`, `c2000-launchpad/FAQ.md`, `c2000-launchpad/FAQ-f28p65x.md`, `ports/bitnetmcu/c2000/`, `data/results/f2800137.csv` and `data/results/f28p65x.csv`. If you find something this file gets wrong on your board, the FAQ is where it should be corrected first.

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-23. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

**LAUNCHXL-F2800137**

How it locks up:

- State "probe half on the USB bus": Probe half on the USB bus: `xdsdfu -e` shows `<<Unknown>>` for it, `frl flash` fails with FRL-E006, and macOS still lists the probe with its serial. First seen 2026-12-21 15:06, three minutes after the lab's own `tools/energytrace/etcap.py --list` hung a second time and was killed (see the LP-AM13E230 row of the same day; this probe is next in serial order). The chip was never reached. A strong inference, not repeated (`docs/research/bench-postmortem-2026-12-23.md`, 2026-12-21)
- State "probe in bootloader mode": Probe left in bootloader mode: CCStudio 21.1.0 started a probe firmware update on connect and stopped with Error -594; USB then lists "Tiva Device Firmware Update" in place of the XDS110. Why the update failed is unexplained (`c2000-launchpad/logs/recovery-2026-12-23/README.md`, 2026-12-23)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

**State: probe half on the USB bus**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Unplug the board's USB cable for 10 s and replug, for the probe half on the USB bus (probe answered by name again after the requested cable pull (not witnessed); main flash read twice equal to the backup. Do not cycle the hub port: on the LP-AM13E230 that took the probe off USB altogether) | hands | proven | `c2000-launchpad/logs/recovery-2026-12-23/README.md`, 2026-12-23 |

**State: probe in bootloader mode**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Unplug the board's USB cable for 10 s and replug, for the probe in bootloader mode (once: the probe came back by name on firmware 3.0.0.45, the last image xdsdfu had downloaded before it reported an error, and the chip answered (DEVICEID 0x06FF0500); do not cycle the hub port) | hands | proven | `c2000-launchpad/logs/recovery-2026-12-23/README.md`, 2026-12-31 |

<details>
<summary>Also tried, did not work (1)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| xdsdfu firmware download (3.0.0.43, then 3.0.0.45) (DFU_ERR_UNSUPPORTED (-5); by the probe's serial xdsdfu finds no device) | remote | failed | `c2000-launchpad/logs/recovery-2026-12-23/README.md`, 2026-12-23 |

</details>

**LAUNCHXL-F28P65X**

No lockup is recorded for this board.

<!-- recovery:end -->
