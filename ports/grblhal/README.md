# grblHAL on the LP-AM13E230: a 3-axis G-code controller with step pulses counted at the pin

Yes, grblHAL runs on the LP-AM13E230: 33 of 33 host checks pass in each of 3 runs, and every step pulse counted at the output pin equals steps-per-mm times the commanded distance, up to 300 kHz asked. No motor or driver board was wired; what was measured is the pin output, counted in firmware. Proof logs: `logs/host-run1.txt`, `logs/host-run2.txt`, `logs/host-run3.txt`. Rebuild: `ports/grblhal/build.sh` (build only).

grblHAL is a G-code motion controller that continues Grbl. No grblHAL example was found in the AM13E2x SDK 26.01.00.03, so this port adds a minimal driver. The image is 144.8 kB of flash and 32.8 kB of RAM (10.8 kB static). The rate delivered over a move tops out near 248 kHz; the script's 90-percent test passed up to 260 to 270 kHz asked (details under Results).

**Status: Works**, with nothing wired, so no motor was turned.

Checked 2026-12-04 on one LP-AM13E230, AM13E2x SDK 26.01.00.03, TI Arm Clang 5.1.1, UniFlash DSLite. 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`python3 -m serial.tools.list_ports` lists it); `<backup folder>` and `<probe serial>` are the read-back backup and the probe's serial number.

Terms: DSLite is TI's command-line flasher (UniFlash); SysConfig is TI's pin and peripheral generator (`board/grblhal.syscfg`); DriverLib is TI's peripheral library; UC4 is the UART the probe's first serial port is wired to; DWT is the Cortex-M33 cycle counter; ISR is an interrupt routine; NVS is non-volatile settings storage; steps-per-mm (grblHAL settings 100 to 102) is how many step pulses make one millimetre; merged pulses are two steps that ran together into one pulse.

## The board

| Part | Fact |
|---|---|
| Chip | AM13E230, Cortex-M33 at 200 MHz, BUSCLK 100 MHz |
| Console | UC4, PA0 TX and PA1 RX, the probe's first serial port, 115200 baud |
| Step outputs | X PB3 (J4 pin 40), Y PB1 (J4 pin 38), Z PB2 (J4 pin 36) |
| Direction outputs | X PB7 (J4 pin 34), Y PA7 (J4 pin 39), Z PA2 (J4 pin 37) |
| Timers | TIMG12 (32-bit) is the stepper timer, TIMG4 (16-bit) the step-pulse timer, both counting 100 MHz undivided |

## What is here

| Part | File |
|---|---|
| grblHAL core, unchanged | `third-party/grblhal-core/` (`README-FRL.md` records source and commit) |
| Driver: timers, step and direction pins, ms tick, proof counters, `$STEPS` | `board/driver.c`, `board/driver.h` |
| Serial stream on UC4 | `board/serial.c` |
| Start-up, pin map and peripherals | `board/main.c`, `board/grblhal.syscfg` |
| Build | `build.sh` |
| Host checks, three-run proof | `host/grbl_host.py` |
| Logs: three runs, map, size, boot times, flash, preflight | `logs/` |
| Result rows | `RESULTS-ROWS.csv`, `RESULTS-ROWS-new-tests.csv` |

**Licence: GPL-3.0.** The grblHAL core (`third-party/grblhal-core/`, tag 20250518, commit 070f80cc5c0d095ff63d5980795b5a15c5bb0202) is GPL-3.0, and `COPYING` is kept in this folder. The driver in `board/` follows grblHAL's own driver structure, so it stays in its own folder under the same licence.

## What the driver does and does not do

- **Stepper.** TIMG12 raises the stepper interrupt; the core's callback sets step and direction outputs; TIMG4 in one-shot mode ends the pulse. Pulse width (`$0`) and step pulse delay work, with a 1 µs minimum.
- **Serial.** UC4 with a 1.0 kB receive ring and a 512 B transmit ring, both serviced in the UART interrupt.
- **Tick.** SysTick at 1 ms.
- **Settings are RAM only.** The non-volatile store is a stub (`NVS_None`): defaults load at every power-up, and changes last until reset or power loss.
- **Limits, probe, control inputs, spindle and coolant are stubbed.** Inputs read as not triggered, outputs are remembered in RAM, and no pin is driven. Homing, probing and the safety door do nothing.

## The proof without a wire

Each step and direction output has its input stage switched on. The step-pulse-off interrupt reads all six pins back through the GPIO input path and counts each step by the direction level it saw. A second counter records every pulse the driver started. `$STEPS` prints the counts per axis and direction, merged pulses, pulse spacing, tick error, interrupt body time and the core's own position; `$STEPS=0` clears them and `$STEPS=Z` also zeroes the machine position. The `?` report carries net pad steps as `PP:x,y,z`, and `$I` lists `[PLUGIN:Pin read-back step counter v1.0]`.

## Ten-minute path

Run from the repo root. Back up the flash first, as `am13e230/AGENTS.md` says, and never write the boot configuration.

```bash
ports/grblhal/build.sh
python3 tools/preflight_image.py am13e230 out-grblhal/grblhal.out   # heuristic: said SAFE, with one check skipped
"$(python3 tools/frl/toolpath.py dslite)" flash -c <ccxml> -e -f -v -r 1 -u -t 60 out-grblhal/grblhal.out
python3 ports/grblhal/host/grbl_host.py --port <port>
```

`<ccxml>` is a copy of `am13e230/AM13E23019_*.ccxml` with your probe's serial set inside it (`am13e230/FAQ.md` says how). DSLite ends with `Failed: Target is not halted` after `Program verification successful`; the image still runs after it (`logs/dslite-flash-final.txt`). The host run ends with `RESULT passed=33 failed=0`. By hand, a terminal at 115200 baud shows the grblHAL welcome line; send `G91`, `G1 X10 F600`, then `$STEPS`. The host script needs pyserial; install it as in the [LP-AM243 FAQ](../../am243x/FAQ.md) ("No module named serial").

## Results

| Measure | Value | Method |
|---|---|---|
| Flash | 144.8 kB | linker map |
| RAM | 32.8 kB: 10.8 kB static, plus 16.0 kB heap and 6.0 kB stack | linker map |
| Start to welcome line, hard reset | 114 to 153 ms | OpenOCD `reset run` (not part of the ten-minute path; a power-up or Ctrl-X also shows the line), host clock |
| Start to welcome line, Ctrl-X | 54 to 60 ms | host clock |
| Host checks | 33 of 33, three runs | `logs/host-run1.txt` to `host-run3.txt` |
| Highest rate the script passed (all steps counted and 90 percent or more of the asked rate delivered over the move) | 260, 260, 270 kHz in runs 1 to 3 | rate sweep, X axis, host clock |
| Highest rate asked, every step still counted | 300 kHz | delivered 240 to 248 kHz; at 280 kHz asked, 207 to 236 kHz |
| Stepper interrupt body | mean about 430 cycles, worst about 950 (4.75 µs) | DWT cycle counter |
| Timer tick error, 20 to 200 kHz | within about 10 cycles (50 ns) | DWT cycle counter against the programmed period |
| Timer tick error at the highest passing rate | -46 to +81 cycles | same |
| Pulse start spacing, minimum | 3.5 to 3.6 µs | DWT cycle counter |

The checks cover: welcome line and `$I`; `$$` read and write; G0 and G1 on each axis; a three-axis diagonal; a G2 arc; a 200-line program; the `?` position after each move; feed hold and resume; a soft reset in the middle of a move; and the step-rate sweep. Each move compares counted steps with steps-per-mm times distance, exactly.

Limit: steps are counted at the output pad, not seen by a motor driver or a scope. The rate sweep uses 1 µs pulses on one axis.

### Against the project's own number

The grblHAL core README (github.com/grblHAL/core) says the core "is able to maintain up to 300kHz of stable, jitter free control pulses", with the note that this is driver and processor dependent. It names no chip or settings. This port counts every step at 300 kHz asked, but the timer tick error grows with rate, so by our reading of the tick-error column "jitter free" holds to about 200 kHz here. The delivered rate is noisy from run to run, and the script's 90-percent test passed up to 260 to 270 kHz asked.

## Changes to upstream

None. `build.sh` builds the core sources as shipped, with the core linked as `grbl/` in the include path.

## The line

**What existed.** grblHAL has drivers for other chips and a template driver. No driver for an AM13 part was found, and no grblHAL example was found in the AM13E2x SDK.

**What was done.** A new driver on the AM13E2x DriverLib and SysConfig, a new serial stream, and a counter that reads the output pins back.

**Problems met.** Six, each with cause and fix, under "If it does not work".

**Verdict.** Works for the stepper engine, the serial protocol and step counting. Not done: real motors, limit and probe inputs, saved settings, spindle PWM.

## If it does not work

### grblHAL prints its welcome line, then hangs at the first G1 move
**Our mistake.** The UART receive-timeout flag was never cleared, so the interrupt re-entered forever. Fix: clear both receive flags in the handler. Found by halting with OpenOCD and reading the program counter.

### Steps are lost and lines error in long streams
**Our mistake.** The 1 ms tick and the UART interrupt both wrote the receive ring. Fix: the tick only pends the UART interrupt, so the ring has one writer.

### Step pulses are far too long
**Tool or docs.** SysConfig sets both timers to divide by 8 with a prescale. Fix: the driver sets divide by 1 and no prescale; measured spacing now matches 100 MHz.

### `ALARM:16` at start-up
**Third-party behavior.** The core raises it when the flash-stub non-volatile store is used. Fix: `NVS_None`, so settings live in RAM only.

### A fatal incompatible-driver alarm at start-up
**Third-party behavior.** The core refuses a driver whose HAL version fields differ from its own. Fix: set the fields as the core expects.

### `$STEPS` gets no answer during a feed hold
**Third-party behavior.** The core runs `$` lines only between motions. The hold check reads `PP:` from the `?` report instead.

### `Failed: Target is not halted` at the end of the flash
Seen after `Program verification successful`, and the image runs afterwards (`logs/dslite-flash-final.txt`). See `am13e230/FAQ.md`.

### Which pins do I wire a stepper driver to?
The J4 table under "The board": STEP and DIR to those pins, common ground, the driver's own supply, and one pulse checked on a scope first.

### Does it need a driver board to test?
No. Steps are counted at the pin, so nothing has to be wired.

## To go further

To turn a motor, wire a driver board's STEP and DIR inputs to the J4 pins in the table above, with a common ground and its own supply, and check one pulse on a scope. For saved settings, limits, probe and spindle, choose free header pins and a flash page for settings.

## Restore

The board runs this image afterwards. To restore the original image, use the read-back backup you took before flashing (see `am13e230/AGENTS.md`): `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`.
