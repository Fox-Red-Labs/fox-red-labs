# grblHAL on the LP-AM13E230: a 3-axis G-code controller with step pulses counted at the pin

Yes, grblHAL runs on the LP-AM13E230: 33 of 33 host checks pass in each of 3 runs, and every step pulse counted at the output pin equals steps-per-mm times the commanded distance, up to 300 kHz asked. No motor or driver board was wired; what was measured is the pin output, counted in firmware. Proof logs: `logs/host-run1.txt`, `logs/host-run2.txt`, `logs/host-run3.txt`. Rebuild: `ports/grblhal/build.sh` (build only).

**Licence: GPL-3.0.** The grblHAL core (`third-party/grblhal-core/`, tag 20250518, commit 070f80cc5c0d095ff63d5980795b5a15c5bb0202) is GPL-3.0, and `COPYING` is kept in this folder. The driver in `board/` follows grblHAL's own driver structure, so it stays in its own folder under the same licence.

grblHAL, a G-code motion controller that continues Grbl, runs on the LP-AM13E230 LaunchPad development kit. No grblHAL example was found in the AM13E2x SDK 26.01.00.03, so this port adds a minimal driver. The firmware answers on the board's USB serial port with the grblHAL welcome line, runs G0, G1, G2 and G3 moves on three axes, and counts every step pulse and direction level at the output pin. No motor and no driver board is wired. The image is 144.8 kB of flash and 32.8 kB of RAM (10.8 kB static). 33 of 33 host checks pass in each of three runs, and every counted step equals steps-per-mm times the commanded distance. Every step was counted up to 300 kHz asked (the highest tried); the rate delivered over a move tops out near 248 kHz, and 90 percent of the asked rate is kept up to 260 to 270 kHz.

**Status: Works**, with nothing wired, so no motor was turned.

Checked 2026-12-04 on one LP-AM13E230, AM13E2x SDK 26.01.00.03, TI Arm Clang 5.1.1, UniFlash DSLite. 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`python3 -m serial.tools.list_ports` lists it) and `<probe serial>` or `<serial>` is the probe's serial number.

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

## What the driver does and does not do

- **Stepper.** TIMG12 raises the stepper interrupt; the core's callback sets step and direction outputs; TIMG4 in one-shot mode ends the pulse. Pulse width (`$0`) and step pulse delay work, with a 1 µs minimum.
- **Serial.** UC4 with a 1.0 kB receive ring and a 512 B transmit ring, both serviced in the UART interrupt.
- **Tick.** SysTick at 1 ms.
- **Settings are RAM only.** The non-volatile store is a stub (`NVS_None`): defaults load at every power-up, and changes last until reset or power loss.
- **Limits, probe, control inputs, spindle and coolant are stubbed.** Inputs read as not triggered, outputs are remembered in RAM, and no pin is driven. Homing, probing and the safety door do nothing.

## The proof without a wire

Each step and direction output has its input stage switched on. The step-pulse-off interrupt reads all six pins back through the GPIO input path and counts each step by the direction level it saw. A second counter records every pulse the driver started. `$STEPS` prints the counts per axis and direction, merged pulses, pulse spacing, tick error, interrupt body time and the core's own position; `$STEPS=0` clears them and `$STEPS=Z` also zeroes the machine position. The `?` report carries net pad steps as `PP:x,y,z`, and `$I` lists `[PLUGIN:Pin read-back step counter v1.0]`.

## Ten-minute path

Back up the flash first, as `am13e230/AGENTS.md` says, and never write the boot configuration.

```bash
ports/grblhal/build.sh
python3 tools/preflight_image.py am13e230 out-grblhal/grblhal.out
"$(python3 tools/frl/toolpath.py dslite)" flash -c am13e230/AM13E23019_<probe serial>.ccxml -e -f -v -r 1 -u -t 60 out-grblhal/grblhal.out
python3 ports/grblhal/host/grbl_host.py --port <port>
```

DSLite ends with `Failed: Target is not halted` after `Program verification successful`; that is harmless here. The host run ends with `RESULT passed=33 failed=0`. By hand, a terminal at 115200 baud shows the grblHAL welcome line; send `G91`, `G1 X10 F600`, then `$STEPS`. The host script needs pyserial; install it as in the [LP-AM243 FAQ](../../am243x/FAQ.md) ("No module named serial").

## Results

| Measure | Value | Method |
|---|---|---|
| Flash | 144.8 kB | linker map |
| RAM | 32.8 kB: 10.8 kB static, plus 16.0 kB heap and 6.0 kB stack | linker map |
| Start to welcome line, hard reset | 114 to 153 ms | OpenOCD reset, host clock |
| Start to welcome line, Ctrl-X | 54 to 60 ms | host clock |
| Host checks | 33 of 33, three runs | `logs/host-run1.txt` to `host-run3.txt` |
| Highest rate with 90 percent or more delivered, all steps counted | 260, 260, 270 kHz | rate sweep, X axis, host clock |
| Highest rate asked, every step still counted | 300 kHz | delivered 240 to 248 kHz |
| Stepper interrupt body | mean about 430 cycles, worst about 950 (4.75 µs) | DWT cycle counter |
| Timer tick error, 20 to 200 kHz | within about 10 cycles (50 ns) | DWT cycle counter against the programmed period |
| Timer tick error at the highest passing rate | -46 to +81 cycles | same |
| Pulse start spacing, minimum | 3.5 to 3.6 µs | DWT cycle counter |

The checks cover: welcome line and `$I`; `$$` read and write; G0 and G1 on each axis; a three-axis diagonal; a G2 arc; a 200-line program; the `?` position after each move; feed hold and resume; a soft reset in the middle of a move; and the step-rate sweep. Each move compares counted steps with steps-per-mm times distance, exactly.

Limit: steps are counted at the output pad, not seen by a motor driver or a scope. The rate sweep uses 1 µs pulses on one axis.

### Against the project's own number

The grblHAL core README (github.com/grblHAL/core) says the core "is able to maintain up to 300kHz of stable, jitter free control pulses", with the note that this is driver and processor dependent. It names no chip or settings. This port counts every step at 300 kHz asked, but the timer tick error grows with rate, so "jitter free" holds to about 200 kHz here, and 90 percent delivery to 260 to 270 kHz.

## Changes to upstream

None. `build.sh` builds the core sources as shipped, with the core linked as `grbl/` in the include path.

## The line

**What existed.** grblHAL has drivers for other chips and a template driver. No driver for an AM13 part was found, and no grblHAL example was found in the AM13E2x SDK.

**What was done.** A new driver on the AM13E2x DriverLib and SysConfig, a new serial stream, and a counter that reads the output pins back.

**Problems met and their fixes.**
1. The firmware printed the welcome line and then stopped at the first move. Cause: the UART receive-timeout flag was never cleared, so the interrupt re-entered forever. Fix: clear both receive flags in the handler. Found by halting with OpenOCD and reading the program counter.
2. Steps were lost and lines errored in long streams. Cause: the 1 ms tick and the UART interrupt both wrote the receive ring. Fix: the tick only pends the UART interrupt, so the ring has one writer.
3. Pulses were far too long. Cause: SysConfig sets both timers to divide by 8 with a prescale. Fix: the driver sets divide by 1 and no prescale, and measured spacing now matches 100 MHz.
4. Flash-stub NVS raises ALARM:16, and a driver whose HAL version fields differ from the core's is refused with a fatal incompatible-driver alarm. Fix: `NVS_None`, and the HAL version fields set as the core expects.
5. `$STEPS` does not answer during a feed hold, because the core runs `$` lines only between motions. The hold check reads `PP:` from the `?` report instead.

**Verdict.** Works for the stepper engine, the serial protocol and step counting. Not done: real motors, limit and probe inputs, saved settings, spindle PWM.

## To go further

To turn a motor, wire a driver board's STEP and DIR inputs to the J4 pins in the table above, with a common ground and its own supply, and check one pulse on a scope. For saved settings, limits, probe and spindle, choose free header pins and a flash page for settings.

## Restore

The board runs this image afterwards. To restore the original image, use the read-back backup you took before flashing (see `am13e230/AGENTS.md`): `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`.
