# Does SimpleFOC run on the LP-AM13E230 with the DRV8376EVM? The loop runs on TI silicon; the motor has not turned yet

Yes for the library, not yet for the motor. SimpleFOC (Arduino-FOC 2.4.0, MIT), the open-source motor-control library, lists no TI chip. It builds for the LP-AM13E230 with no change to its files: 22.5 kB of flash, and 160 lines of port code (143 in the chip layer, 17 changed in the pin file) plus a 146-line sketch. Its control loop runs in 6.7 µs (open loop) and 9.6 µs (closed loop on the Halls) per pass on the 200 MHz core, timed on a still rotor so no Hall edge was handled. **The motor has not turned yet:** on 2026-11-03 the DRV8376EVM's bus sense read 3.7 V, which looks like a floating input; whether the 12 V supply was connected was not recorded, and the firmware stops at that check by design.

Questions and fixes for this port: [FAQ.md](FAQ.md). Terms: [docs/vocab.md](../../docs/vocab.md), [LP-AM13E230 FAQ](../../am13e230/FAQ.md). FOC (field-oriented control): the motor's phase voltages are set from the rotor angle so the torque stays steady. Open-loop velocity: SimpleFOC turns the field at the commanded speed and never looks at the shaft. DriverLib: TI's C library for the chip's peripherals. MCPWM4: the chip's motor PWM unit (the DRV8376EVM's six inputs are wired to it). DWT counter: the Arm core's cycle counter, used to time the loop. SVPWM (space-vector PWM): the way SimpleFOC turns an angle and a voltage into three duty cycles. TMU: the trig math unit that TI's own FOC code uses; this port does not. nFAULT: the driver chip's fault pin, low when it reports a fault. Hall sectors: the six rotor-angle zones the three Hall sensors report. 1 kB = 1,024 bytes.

## How SimpleFOC is ported to the LP-AM13E230, and why this way

SimpleFOC is written for the Arduino API, but its chip-specific part is small and named: `src/drivers/hardware_api.h` lists the functions a new chip supplies (`_configure6PWM`, `_writeDutyCycle6PWM`), and the core files use about a dozen Arduino calls (`micros`, `digitalRead`, `pinMode`, `delay`) plus a `Print` class.

| Route | Verdict |
|---|---|
| The Arduino framework with a TI core | Rejected: the lab found no Arduino core for the AM13, and Zephyr's board for this kit has no LED, GPIO or serial driver (Zephyr `main`, 2026-10-10; `am13e230/FAQ.md`). A PWM or ADC driver was not checked. |
| Rewrite the SimpleFOC math in C | Rejected: it would no longer be SimpleFOC, and the library's value is that its classes, tuning and examples carry over. |
| **SimpleFOC unmodified, its own `hardware_api.h` layer implemented on TI DriverLib, an `Arduino.h` shim, TI Arm Clang, no framework** | **Taken.** `hal/am13_hal.cpp` (81 lines) implements the 6-PWM entry points on MCPWM4 and the Arduino calls on the DWT counter and GPIO; `shim/Arduino.h` (62 lines) holds constants and a `Print` that discards its text. |

Choices that follow from it:

- **6-PWM driver, not 3-PWM.** 6-PWM means one input per half-bridge switch (six); 3-PWM means one per phase with the driver deriving the other switch. The DRV8376 takes six inputs. The lab's proven pin file (`am13e230/bldc-drv8376/bldc.syscfg`, 17 lines changed here: the UART removed) puts each B output as the complement of its A output, and the driver adds the dead time (the short pause between one switch turning off and its partner turning on, so both never conduct; the lab's sine image ran that way). The `dead_zone` argument is therefore unused.
- **Polling, not interrupts, for the Halls.** SimpleFOC's `HallSensor` has a polling mode: `loopFOC()` reads the three pins every pass. The sensor class is used as shipped.
- **Voltage mode only.** SimpleFOC's current-sense path (`LowsideCurrentSense`) needs another per-chip layer (`_configureADCLowSide`); not written. The sketch reads the three sense outputs itself, for the over-current trip and the log.
- **The sketch runs unattended** and writes `g_log` in RAM; a probe read halts the core, so it reads once, after the driver is off (`tools/run_simplefoc.py`). Guards, all in `app/main.cpp`: bus 8 to 15 V, nFAULT, 1.5 A on four passes in a row, a Hall edge every second in closed loop, time caps, driver off on any exit. The sense gain (1 V/A) is the lab's unverified assumption.

## What we expected from SimpleFOC on the LP-AM13E230, before any run

| Quantity | Expected | Why |
|---|---|---|
| Flash | 20 to 30 kB | Seven small classes, no TMU, no real-time library; TI's FOC image is 61.7 kB (that figure is in the results row but its map was not saved). |
| Loop time per pass | 6 to 12 µs open loop, 8 to 15 µs closed loop | Float math at 200 MHz with a look-up sine; TI's control interrupt is at most 5 µs with the TMU and a current loop. |
| Open loop, 20 Hz electrical (300 rpm) | Turns at exactly the commanded speed, peak current 0.3 to 0.5 A | V/f ramp from 0.25 V; back-EMF at 20 Hz is 0.73 V. |
| Closed loop on the Halls | Holds 300 rpm, with more speed ripple than TI's 2.5 to 4.1 percent | SimpleFOC's angle from a Hall sensor moves in 60 degree steps, and the motor's sectors are uneven (14.7 to 18.4 percent of a turn, measured in the six-step program: `am13e230/bldc-drv8376/README.md`, "Hall sector widths"). |

## What was measured for SimpleFOC on the LP-AM13E230

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Flash used | 22.5 kB (TI's Hall FOC port: 61.7 kB, map not saved) | TI Arm Clang 5.1.1.LTS `-O2`; text 23,080 plus data 4; includes the sketch and the log code | measured | `port_flash_bytes` row; the linker map was not saved |
| SimpleFOC unmodified | 0 files changed; the 10 library files `build.sh` compiles are 2,579 lines (`wc -l`) | the 61 kept files match `SHA256SUMS` in `third-party/simplefoc/` | measured | `third-party/simplefoc/SOURCE.md` |
| Port code | 160 lines (hal 81, shim 62, pin file 17 changed) plus sketch 146 | non-blank lines; TI's port changed about 650 lines of its 14,400 | measured | `simplefoc_glue_lines` rows |
| Loop pass, open loop | 1.35k cycles mean (6.74 µs), 1.57k worst; 957,817 passes | `loopFOC()` + `move()`, DWT counter, no motor power, driver enabled, 20 kHz PWM; rotor still and Hall pins constant, so no edge handling ran (`n_edge` 0 in `analysis.json`) | measured | `simplefoc_loop_cycles` row, `results/2026-11-03-dry/` |
| Loop pass, closed loop | 1.92k cycles mean (9.58 µs), 1.92k worst; 714,602 passes | same, Hall polling and SVPWM included, alignment skipped, no Hall edge | measured | same |
| Speed ripple, current, spin | not run | bus sense 3.7 V on the real run | waiting | `motor_speed_ripple` rows (status waiting) |

TI's numbers on the same hardware, for the comparison to fill: 2.5 to 4.1 percent speed ripple at 20 Hz, peak current 0.48 to 0.58 A, control interrupt at most 5 µs (`am13e230/foc-drv8376/README.md`, `data/results/am13e230.csv`). The two loops are not the same work: TI's runs a current loop with the TMU in an interrupt while the motor spins, SimpleFOC's here is voltage mode on a still rotor, so the 6.7 and 9.6 µs include no Hall-edge handling and are not a like-for-like comparison with TI's 5 µs.

## Build and run SimpleFOC on the LP-AM13E230 (the motor run waits on the supply)

Needs a Mac with AM13E2x SDK 26.01.00.03 in `/Applications/ti/am13e230x_sdk_26_01_00_03`, CCStudio 21.0.1 (its TI Arm Clang 5.1.1.LTS) and SysConfig 1.28.0 in `/Applications/ti/sysconfig_1.28.0`; those paths are fixed at the top of `build.sh`. The build runs without a board.

1. Build SimpleFOC: `OUT=<folder outside the repo> ports/simplefoc/build.sh`. The image is `$OUT/simplefoc/simplefoc.out` (default `./out/simplefoc/simplefoc.out` under the folder you run it from). `FRL_DRY=1` builds the check that needs no motor supply.
2. Wire as for the six-step program (`am13e230/bldc-drv8376/README.md`, "Hardware"): the 12 V motor supply on the DRV8376EVM's VBAT and PGND, USB-C last.
3. Back up the flash (`python3 tools/frl/frl.py backup --board am13e230 --probe <probe serial>`), then run: `python3 ports/simplefoc/tools/run_simplefoc.py <simplefoc.out> --serial <probe serial> --out <folder> --wait 70`. (If several programs share the probe, take the lab's probe lock first; one program does not need it.)
4. It prints the analysis: speed ripple over the last 5 s of each 8 s hold, peak current, loop time, and the status of each run. The full run takes about 60 s.

## If SimpleFOC on the LP-AM13E230 stops: what the status means

More in [FAQ.md](FAQ.md).

- `no bus voltage` and `vm_V` near 3.7: the bus sense is reading a floating input; connect the 12 V supply to VBAT and PGND on the DRV8376EVM and run again.
- The closed-loop run (the second run in the output) stops with `sensor align failed` or `no Hall edge`: SimpleFOC's alignment needs a free shaft; check the five Hall wires (three signals, HALL A, B and C, plus HALL POWER and HALL GROUND) and that S6 and S4 are on BP. Neither status has been seen on hardware.
- `overcurrent trip`: the sense gain is unverified; read `ipk_mA` before raising `TRIP_MA`.

## Where the SimpleFOC LP-AM13E230 facts come from

Checked 2026-11-03 on an Intel Mac, macOS 15.7.9: AM13E2x SDK 26.01.00.03.STS, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, DSLite from UniFlash 9.6.0, probe firmware 3.0.0.41, one Rev E2 LP-AM13E230. Files: `results/2026-11-03-dry/`, `results/2026-11-03-run1/`, `data/results/am13e230.csv`, experiment `docs/experiments/2026-11-03-am13e230-simplefoc.md`. Credit: SimpleFOC by Antun Skuric and contributors (MIT). Not affiliated with TI or the SimpleFOC project.
