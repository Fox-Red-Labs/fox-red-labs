# AI assistant notes for the RCWL-1601 parking sensor build on MSPM0 LaunchPad kits

Short facts for an assistant helping with this build. Each line names the run or file it comes from. Fixes for problems: the hobby builds FAQ. Terms: [docs/vocab.md](../../../docs/vocab.md).

| Fact | From |
|---|---|
| Build and flash with `./build.sh --board <mspm0g3519, mspm0g3507 or mspm0l1306> --flash` from this folder. On the LP-MSPM0G3507 that took 69 s from a built tree: build, backup, flash, read-back | `../RESULTS.md`, section "Builds 1 and 3 with nothing wired" |
| The pins come from `PINS.md`, one table per board | `PINS.md`, written by `../gen_boards.py` |
| With no sensor the program prints `parking-sensor ready`, then `dist=none` ten times a second (mean period 0.099 s) and never a distance. That is correct: the echo input has its pull-up on and the wait ends at 30 ms | `../logs/g3519-noparts-boot-2026-12-13.txt`, `../logs/g3507-noparts-boot-2026-12-13.txt`, `app.c` |
| So `dist=none` with a sensor fitted points at the echo wire or the sensor's power first | the same logs; `../FAQ.md`, "The parking sensor prints `dist=none`" |
| Not run on any board: a distance reading, the beep. Do not tell the reader these work; distances of 120, 20 and 60 cm pass a host test with a scripted echo only | `../RESULTS.md`, `../host/test_all.c` |
| The echo is timed by polling the pin against the free-running SysTick counter, not by a timer capture. The time per loop pass on the chip has not been measured | `app.c`, `../RESULTS.md` "Did not run" |
| Use the RCWL-1601 at 3.3 V. The kit's HC-SR04 is a 5 V part whose echo would put 5 V on the pin | `PINS.md` |
| The buzzer gets 1 kOhm in series. The pin is a standard-drive pin, rated 6 mA at most. Calculated, not measured; the loudness through 1 kOhm has not been heard | `../FAQ.md`, "Which resistor goes with the LED and the buzzer?" |
| A debugger attach resets the board, so the ready line can print twice or arrive cut short; one run on the LP-MSPM0G3519 failed its check on such a line | `../logs/g3519-noparts-boot-2026-12-13.txt`, run 1 |
| On the LP-MSPM0G3507, if `frl restore` fails, run it again | `../FAQ.md`, "`frl restore` fails on the LP-MSPM0G3507" |
| The program starts by itself after `./build.sh --flash`. With a copy of the repository from before 2026-12-13 the board stays silent after the flash until its reset button (NRST) is pressed | `../RESULTS.md`, section "After the flash, does it start?" |
