# AI assistant notes for the button, knob and dimmer build on MSPM0 LaunchPad kits

Short facts for an assistant helping with this build. Each line names the run or file it comes from. Fixes for problems: the hobby builds FAQ. Terms: [docs/vocab.md](../../../docs/vocab.md).

| Fact | From |
|---|---|
| Build and flash with `./build.sh --board <mspm0g3519, mspm0g3507 or mspm0l1306> --flash` from this folder. It backs the board up before it writes and reads the flash back | `build.sh`; the same script ran for the parking sensor on the LP-MSPM0G3507, `../RESULTS.md` |
| The pins come from `PINS.md`, one table per board. Do not take a pin from memory or from another board's table | `PINS.md`, written by `../gen_boards.py` |
| With nothing wired the program prints `button-knob-dim ready`, then `adc=<n> led=on duty=<n>` every 0.49 to 0.50 s at 115200 baud. The adc value wanders because the pin floats | `../logs/g3519-noparts-boot-2026-12-13.txt`, `../logs/g3507-noparts-boot-2026-12-13.txt` |
| duty is adc x 100 / 4095 in whole numbers, on every line | the same two logs |
| On the LP-MSPM0G3519 the PWM is TIMA1 at 1 kHz on PB27, which is also the board's green LED2, so the dimming shows with no outside LED | `../logs/g3519-flash-test.txt`, `PINS.md` |
| Not run on any board: a press of S2, a knob, an outside LED. Do not tell the reader these work; they pass a host test only | `../RESULTS.md`, `../host/test_all.c` |
| The LED's series resistor is 1 kOhm. The pin is a standard-drive pin, rated 6 mA at most; 220 Ohm would sit at that limit. Calculated, not measured | `../FAQ.md`, "Which resistor goes with the LED and the buzzer?" |
| The program starts by itself after `./build.sh --flash`: 16 lines in the first 8 s with no reset. With a copy of the repository from before 2026-12-13 the board stays silent after the flash until its reset button (NRST) is pressed | `../RESULTS.md`, section "After the flash, does it start?" |
| A debugger attach resets the board, so the ready line can print twice or arrive cut short | the two logs of 2026-12-13 |
| On the LP-MSPM0G3507, if `frl restore` fails, run it again | `../FAQ.md`, "`frl restore` fails on the LP-MSPM0G3507" |
