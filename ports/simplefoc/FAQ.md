# SimpleFOC on the LP-AM13E230: questions and fixes

Questions for the SimpleFOC port in [README.md](README.md), on the LP-AM13E230 with the DRV8376EVM. Terms: [docs/vocab.md](../../docs/vocab.md), [LP-AM13E230 FAQ](../../am13e230/FAQ.md). Status strings are the ones `tools/run_simplefoc.py` prints from the firmware's log.

### Does SimpleFOC run on the LP-AM13E230?

The library builds and its control loop runs; the motor has not turned yet. Arduino-FOC 2.4.0 builds with none of its files changed (22.5 kB of flash) and loops in 6.7 µs (open loop) and 9.6 µs (closed loop on the Halls) on a still rotor. The real run stopped at the bus check on 2026-11-03, so no speed or current number exists.

### The bus reads 3.7 V and the run stops with `no bus voltage`. Is the supply broken?

Connect the 12 V supply to VBAT and PGND on the DRV8376EVM, then run again. 3.7 V looks like a floating input, and the three current-sense outputs read 0 counts, but whether the supply was connected on 2026-11-03 was not recorded. No firmware here switches the supply.

### Why does this port use 6-PWM and not 3-PWM?

The DRV8376EVM takes six PWM inputs, so SimpleFOC's 6-PWM driver class fits it. The pin file puts each B output as the complement of its A output and the driver adds the dead time (the pause between one switch turning off and its partner turning on), so SimpleFOC's `dead_zone` argument is unused.

### Can I use my own motor?

Probably, if it has Hall sensors and the EVM's voltage range suits it; it is not tested. Only the Anaheim BLY171S-24V-4000 was wired. The guards (bus 8 to 15 V, 1.5 A trip, Hall edge every second in closed loop) and the 1 V per amp sense gain are set for it, and the gain is the lab's unverified assumption.

### Why is there no serial console?

The sketch keeps a log in RAM and the probe reads it once after the run. A probe read halts the core, so reading while the motor spins would stop it; the UART was also removed from the pin file. `tools/run_simplefoc.py` reads the log and prints the analysis.

### Status `nFAULT low at wake`

The driver reported a fault before the run began, so the firmware put it back to sleep. Expected from the code, not yet seen on hardware. Check the motor wiring and the EVM's fault LED, then reset.

### Status `no bus voltage`

The bus sense was under 8 V at the start. Seen on hardware on 2026-11-03 at 3.7 V; see the bus question above.

### Status `bus out of range`

The bus left 8 to 15 V during a run, so the driver was turned off. Expected, not yet seen. Use a 12 V supply that holds its voltage under load.

### Status `nFAULT during run`

The driver raised nFAULT while the motor ran. Expected, not yet seen. The cause (over-current, over-temperature or a supply dip) is not recorded by the firmware.

### Status `driver init failed`

SimpleFOC's `driver.init()` returned false, so no PWM started. Expected, not yet seen; it would mean a bad PWM setting in `hal/am13_hal.cpp` or the pin file.

### Status `sensor align failed`

SimpleFOC's `initFOC()` could not find the sensor direction in closed loop. Expected, not yet seen. Alignment needs a free shaft; check the five Hall wires (HALL A, B, C plus HALL POWER and HALL GROUND) and that S6 and S4 are on BP.

### Status `no Hall edge`

No Hall edge arrived for a second while the field was turning in closed loop. Expected, not yet seen. Same checks as `sensor align failed`; also confirm the EVM's hall-power jumper J13 is on the 5 V position.

### Status `overcurrent trip`

Phase current went over `TRIP_MA` (1.5 A) on four passes in a row. Expected, not yet seen. The 1 V per amp sense gain is unverified, so read `ipk_mA` in the analysis before raising `TRIP_MA`.
