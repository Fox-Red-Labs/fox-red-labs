<!-- experiment
id: E343
board: LAUNCHXL-F2800137
date: 2026-11-13
status: works
reached: run
line: 114 driverlib test cases for 12 blocks of the F2800137 pass in 3 of 3 runs with no wires, and the maths of an open-source STM32 FOC library runs on the chip with one changed line
stop: wire-needing faults (SCI framing, I2C bus, CAN bus, ADC accuracy), a power cut on the chip, and the library's STM32 PWM driver, which is mapped but not moved
-->
# Do the F2800137's building blocks hold up to the driver-quality tests, and can an open-source STM32 motor library's maths run on it?

Terms: [docs/vocab.md](../vocab.md), [LAUNCHXL-F2800137 FAQ](../../c2000-launchpad/FAQ.md#driver-tests-no-wires). FOC: field-oriented control. eCAP: capture module. XINT: external interrupt. X-bar: the crossbar that routes a pin or module signal to another module. WDRS: the watchdog-reset cause bit. RESC: the reset-cause register. SCIB: serial port B. WEPROT: the flash write-protect registers. KVS: key-value store. 1 kB = 1,024 bytes; 1 MB = 1,048,576 bytes.

**Short answer.** Yes for what can be tested without wires. 114 cases in five of the six classes of `docs/driver-quality-standard.md` (the sixth, Portability, needs the same source on a second TI family, so it has no column; [FAQ](../../c2000-launchpad/FAQ.md#what-does-the-driver-test-run-cover-and-what-does-it-leave-out)) ran on one LAUNCHXL-F2800137 three times and passed every time, and the portable maths of sirojudinMunir/stm32-FOC (MIT) built for the C28x with one changed line and gave the host's numbers (14 of 16 lines equal, two sums within 0.06 percent). Four of the tests were also run against a deliberately broken call and failed as they should.

**Question.** The MSPM0 got driver tests and a translation layer for ST's HAL. Does the C2000 family get the same: tests per building block, tables for the motor-control code engineers move from, and one open-source library proving the route?

**Vendor position.** TI's C2000Ware driverlib and its examples cover each block, and TI names no ST or Microchip migration tables for C2000 (not searched beyond C2000Ware 26.02 and the CCStudio migration skill). The F280013x device headers have no DMA or CLA register file; this chip has no such block.

**What we tried.**

Tests: `c2000-launchpad/bench/driver-tests/` (nine RAM images and one reset test, see its README). Every loopback is on the chip: the pad reads back its own output, the input X-bar sends ePWM pads to two eCAP modules and to the eQEP, SCIB, SPIA, DCAN and I2CA run in their loopback modes, and the ADC converts the temperature sensor on ePWM triggers. Each expectation was written in the source before the run. Flash backed up on arrival and untouched (RAM loads only).

Tables: `data/porting/apis/stm32-hal-motor.json` (8 ST call patterns, names checked against the STM32G4 and STM32F4 HAL headers on GitHub), `data/porting/apis/dspic33-plib.json` (the dsPIC33 legacy peripheral library, Motor Control Library and MCC PWM driver names from Microchip's pages), 7 new idioms, and 11 C2000 implementations in `data/porting/impl/c2000.json` with their proofs.

Library: `ports/stm32-foc-c2000/`.

**How far it got.**

| Block | Cases (normal, boundaries, faults, concurrency, soak) | Note |
|---|---|---|
| GPIO (with XINT) and CPU timers | 21 | 10,000 edges at 20 kHz none lost; main loop ran 2.95 million passes meanwhile |
| SCI, SPI | 11, 12 | 1.8 Mbaud and 7.5 MHz 20 s soaks with 0 errors (SCI 3.26 MB, SPI 6.15 million 16-bit words; `logs/pass1/sci.log`, `spi.log`) |
| DCAN, I2C | 13, 1 | CAN 125 k to 1 M, ids 0x001 to 0x1FFFFFFF, filter; I2C digital loopback one byte |
| ePWM and eCAP | 21 | 1 kHz period 120000 counts, dead band 0 to 1023 ticks, sync, trip zone, 6 MHz, 0.98 s period, counter wrap |
| ADC | 10 | 10,000 interrupts in 100 ms at 100 kHz triggers, 200,000 in 20 s, no overflow |
| eQEP | 7 | 400 counts per 20 ms at 5 kHz, sign follows phase |
| Watchdog | 11 + 2 | 20 of 20 real resets read WDRS in RESC |
| Flash read | 5 | CRC of the first sector, the last sector and the whole array equals the backup file |

Findings from expectations that were wrong (the measurement replaced them). Each has a [FAQ entry](../../c2000-launchpad/FAQ.md#driver-tests-no-wires) with its log:
- The ePWM clock is SYSCLK, not half. **Our mistake.** [FAQ](../../c2000-launchpad/FAQ.md#is-the-f2800137s-epwm-clock-sysclk-or-half-of-it).
- The dead-band counter ticks at the time-base clock. **Our mistake.** [FAQ](../../c2000-launchpad/FAQ.md#does-the-epwm-dead-band-counter-tick-at-sysclk-or-at-the-time-base-clock).
- The SCI receive FIFO drops the oldest byte on overrun, not the newest. **Chip limit.** [FAQ](../../c2000-launchpad/FAQ.md#what-does-the-sci-receive-fifo-do-when-17-bytes-arrive-with-nobody-reading).
- The eQEP counted 4 per cycle (400 in 100 cycles) with a 2X-resolution setting. **Unknown (suspected: Tool or docs).** [FAQ](../../c2000-launchpad/FAQ.md#why-does-the-eqep-count-4-per-cycle-in-my-loopback-test).
- The HSPCLKDIV code 14 divides by 14. **Our mistake.** [FAQ](../../c2000-launchpad/FAQ.md#why-does-an-epwm-prescale-of-hspclkdiv-code-14-give-a-divide-of-14).
- A pulse of 1 tick (8 ns) comes through the pad and the input X-bar. **Our mistake.** [FAQ](../../c2000-launchpad/FAQ.md#does-a-1-tick-8-ns-pulse-get-through-the-pad-and-the-input-x-bar).
- Wait state 0 reads the array wrong; wait states 1 to 3 read it correctly at room temperature. `t_flash.c` and `flash.log` show a checksum mismatch ("corrupt reads seen at ws0") with cache, prefetch and ECC off, not a fault or a jump to the error handler. **Chip limit.** [FAQ](../../c2000-launchpad/FAQ.md#what-happens-when-i-read-flash-with-0-wait-states-at-120-mhz).
The four deliberately broken control runs (`CONTROL` lines, all seen failing, no FAQ entries) are saved in `c2000-launchpad/bench/driver-tests/logs/pass1/` to `pass3/`: `gpiotimer.log` (a separate load and store loses an interrupt's toggle; the C28x atomic `|=` does not), `spi.log` (read before done returns stale data), `pwm.log` (unshadowed duty update gives odd pulses), `wdreset.log` (watchdog cause bit clear when not armed).

Library: 16 output lines compared, 14 equal. One line changed in 616 (`LUT_SIZE`), `uint8_t` by preinclude, 87.9 kB image. The map tool finds all 25 HAL call sites of the project's PWM driver in the new tables; two idioms (GPIO write, clock tree) have no C2000 implementation yet.

Flash write side: a two-sector key-value store (`kvs/`) with a commit word per record. On the host, 2,178 power cuts (two runs of 1,089 cuts, one per erase-cut style, half-erased and garbage; every program word and every erase) leave the store readable with the old or the new value (`logs/kvs_host.log`). The cuts fall across one run of 400 sets, which makes 3,356 flash events with no cut; a second build with the undefined-behaviour checker (UBSAN) cut at every 9th point, 242 cuts (121 per style), with 0 failures. With the commit check removed, the garbage-style run fails 516 of its 1,089 cuts (the mutant run in the same log shows only that style). The Flash API layer ran on the chip on 2026-11-13 (see Flash write on the chip below).

**Flash write on the chip (2026-11-13, after the go).** Whole flash backed up first (256 kB read twice, identical, sha256 bf2e8054..., equal to the as-received file). `t_flashwrite.c` (19 cases) runs from RAM through `kvs/kvs_fapi.c` and touches only sectors 124 and 125 (0x9F000 and 0x9F400): erase both, check blank, program 127 units of 8 words each with a pattern, read back, erase one and check the other kept its data, then 400 key-value sets that swap banks 4 times, then erase both. All 19 passed in two runs, each started from a restored flash; the log of the second is kept (`bench/driver-tests/logs/flashwrite`). A sector erase takes 2.03 ms, 127 program units take 8.39 ms (66 us each). The two neighbour sectors' checksum did not change. The board was restored from the backup twice with read-back (sha256 equal each time), and a fresh backup after the second restore read identical. Findings: in CMDWEPROTA and CMDWEPROTB a set bit protects its sectors, so the layer's first version (bits set for the sectors to write) was refused by the chip, status 0x11, nothing erased (that run's log was not saved); the layer accepts a status of 0 or 3 (3 is done and passed in TI's example) after an erase or a program, and the failure codes stayed 0, but the raw status was not logged; the status must be cleared before each command, as in TI's `flashapi_ex1_programming.c`. FAQ: [write protect](../../c2000-launchpad/FAQ.md#why-did-the-flash-api-refuse-to-erase-my-sectors-and-is-the-write-protect-bit-inverted), [status 3](../../c2000-launchpad/FAQ.md#why-is-the-flash-api-status-3-after-a-good-erase-or-program-and-why-must-i-clear-it-first). Not run on the chip: a power cut in the middle of an erase or a program (needs the reset wire).

**The line.** No technical limit stopped the tests. Two stops are the bench: five fault classes need a wire or a second device (pin numbers from TI's SPRUJ33A), and the long soaks ran 20 s, not 4 h.

**Ideas we did not try.** The STM32 PWM driver moved by a `TIMx->CCRn` shim; I2C and CAN with a second device; a motor on the ePWM and eQEP; SimpleFOC (C++11; cl2000 compiles C++03 only).

**Limits.** One board, room temperature, no wires. Not shown: the pin-driven trip zone, any quadrature phase-error behavior (the flag did not set for in-phase edges, cause unknown), I2C beyond one byte, DMA (the chip has none), CLA (none), a power cut during a flash write. The soaks are 20 s runs. Table entries for the dsPIC33 side are `reported` from Microchip's pages and a source-tree listing; no dsPIC code was built or run.
