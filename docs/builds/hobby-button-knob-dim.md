# Button, knob and dimmer on a breadboard

The board's S2 button toggles an LED, then a knob sets how bright it is.

The page: [site/project-hobby-button-knob-dim.html](../../site/project-hobby-button-knob-dim.html). This file is its text. Terms: [vocabulary](../vocab.md).

<!-- generated from site/data/projects.json by tools/render_build_md.py; edit the data, not this file -->

## Button, knob and dimmer

The board's S2 button, one knob, one LED, on a breadboard.

Boards: g3519.

Folders this version uses (in a sparse clone, fetch them first, then read `portability/hobby/button-knob-dim/AGENTS.md`):

```bash
git sparse-checkout add portability/hobby/button-knob-dim/
```

### Parts

| Part | Quantity | What it is for |
|---|---|---|
| LP-MSPM0G3519 LaunchPad development kit | 1 | the board, with the S2 button the build reads |
| Freenove Ultimate Starter Kit for Raspberry Pi Pico, board not included (FNK0058) | 1 | a red LED, a 1 kOhm resistor and a 10 kOhm knob (potentiometer) |

### Before you start

- The code is in this repository. Clone it first: `git clone --depth 1 https://github.com/Fox-Red-Labs/fox-red-labs.git`. This page calls the folder you clone it into `<repository folder>`; every command below runs from inside it.
- Three free TI tools from ti.com: the MSPM0 SDK, SysConfig and TI Arm Clang. The build stops and names the missing tool and its download page when one is absent.

On Linux or Windows: the steps were recorded on a Mac, so paths and port names in them are the Mac ones.

| | macOS (recorded) | Linux | Windows |
|---|---|---|---|
| TI's tools | `/Applications/ti`, or `~/ti` | `~/ti` (also searched: `/opt/ti`) | `C:\ti` (also searched: `%USERPROFILE%\ti`) |
| Serial port | `/dev/cu.usbmodem<serial>1` | `/dev/ttyACM0` (by name: `/dev/serial/by-id/*<serial>*-if00*`) | `COM<n>`, named "XDS110 Class Application/User UART" in Device Manager |
| Probe access | nothing to do | one udev rule, [how](../install-routes.md#linux-let-your-user-open-the-probe) | the XDS110 USB driver from UniFlash or CCStudio |

Your probe's serial on any system: `python3 tools/frl/frl.py detect`. Not run on a board under Linux or Windows. Everything else that differs: [the full table](../install-routes.md#your-computer).

### Wiring

The button is S2 on the board and needs no wire. The knob's outer pins go to 3.3 V and ground, and its middle pin to the analog pin. The LED goes from its pin through the resistor to ground. Serial output needs no wiring: it goes through the board's USB debugger at 115200 baud.

| Module pin | Board pin | What it is | Needed |
|---|---|---|---|
| Button S2 | onboard (PB3) | the board's S2 button; no wire needed | required |
| LED, long leg, through the resistor | J3 pin 28 (PB27) | PWM output | required |
| LED, short leg | J2 pin 20 (GND) | ground | required |
| Knob, middle pin (wiper) | J1 pin 2 (PA14) | analog input | required |
| Knob, outer pin 1 | J1 pin 1 (3V3) | power, 3.3 V only | required |
| Knob, outer pin 2 | J2 pin 20 (GND) | ground | required |

### Steps

1. **Bench.** With the USB cable unplugged, put the LED with its resistor and the knob on the breadboard and wire them as in the pin table. The button is S2 on the board, so it needs no wire.

   You should see: Two small circuits on the breadboard, each ending at the LaunchPad. Nothing is lit.

   If the LED never lights later, turn it around: the long leg goes to the resistor side.

2. **Terminal.** Build and flash the program. Plug the board into your computer with the USB cable first. The script is a bash script. Not run on Linux or Windows.

   ```text
   cd portability/hobby/button-knob-dim && ./build.sh --board mspm0g3519 --flash
   ```

   You should see: The build finishes and the flash reports done.

   If the build stops and names a missing tool, install that tool from the page it names and run the command again. If the flash cannot find the board, try another USB cable: a charge-only cable looks the same.

3. **Bench.** Press S2, the button on the board.

   You should see: The LED toggles on each press.

   If nothing happens, check that the LED's resistor leg is on J3 pin 28 and its other leg on ground. The pins are listed in `portability/hobby/button-knob-dim/PINS.md`.

4. **Bench.** Turn the knob slowly from one end to the other.

   You should see: The LED gets brighter as you turn one way and dimmer the other way. The serial port (115200 baud) prints a line like `adc=914 led=on duty=22` twice a second. To read the port, see "Where is the serial output on a Mac?" in `portability/hobby/FAQ.md`.

   If it only jumps between off and full, the middle pin is probably on a digital pin: check the pin table. Swapped outer pins only reverse the direction.

5. **Bench.** Open `portability/hobby/button-knob-dim/app.c` in a text editor. Change `PWM_PERIOD_US`, stop the knob at half brightness, or make S2 hold the LED on for two seconds. Run the command from step 2 after each change.

   You should see: The change shows within seconds of the flash.

   If the old behavior is still there, run the command from the build step again and wait for done. If it reports done and nothing changes, press the reset button on the board (NRST).

### Expected result

S2 toggles the LED and the knob sets its brightness from off to full. The PWM rate is 1 kHz by design.

### What this shows

- A knob, an LED and one resistor connect to a LaunchPad with five wires; the button is already on the board.
- Digital input, analog input and PWM output are three separate peripherals; this build uses each once.

### Limits

- A press of S2, a turned knob and an LED seen dimming: the program has run only with nothing wired. On the LP-MSPM0G3519 it printed its line twice a second and set the PWM high time from the analog reading.
- Any timing or brightness figure: those are measured at the first run.
- The LED is driven straight from a pin through 1 kOhm, about 1.5 mA by calculation. A standard pin of this chip is rated for 6 mA at most, and the kit's 220 Ohm resistor would sit at that limit.
- The pins are listed in the build folder's PINS.md, one table per board. Fixes for the problems named on this page are in `portability/hobby/FAQ.md`.

### Numbers and sources

| | Value | Source |
|---|---|---|
| Size on the LP-MSPM0G3507 | 3.2 kB flash of 128 kB, 712 B RAM of 32 kB (the linker reserves 512 B of the RAM for the stack) | `portability/hobby/README.md` |
| Size on the LP-MSPM0G3519 | 3.2 kB flash of 512 kB, 456 B RAM of 128 kB | `portability/hobby/README.md` |
| Size on the LP-MSPM0L1306 | 3.2 kB flash of 64 kB, 268 B RAM of 4 kB | `portability/hobby/README.md` |
| Build | MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS at -Os, SysConfig 1.28.0, built 2026-11-08 | `portability/hobby/README.md` |

## Button, knob and dimmer

The board's S2 button, one knob, one LED, on a breadboard.

Boards: g3507.

Folders this version uses (in a sparse clone, fetch them first, then read `portability/hobby/button-knob-dim/AGENTS.md`):

```bash
git sparse-checkout add portability/hobby/button-knob-dim/
```

### Parts

| Part | Quantity | What it is for |
|---|---|---|
| LP-MSPM0G3507 LaunchPad development kit | 1 | the board, with the S2 button the build reads |
| Freenove Ultimate Starter Kit for Raspberry Pi Pico, board not included (FNK0058) | 1 | a red LED, a 1 kOhm resistor and a 10 kOhm knob (potentiometer) |

### Before you start

- The code is in this repository. Clone it first: `git clone --depth 1 https://github.com/Fox-Red-Labs/fox-red-labs.git`. This page calls the folder you clone it into `<repository folder>`; every command below runs from inside it.
- Three free TI tools from ti.com: the MSPM0 SDK, SysConfig and TI Arm Clang. The build stops and names the missing tool and its download page when one is absent.

On Linux or Windows: the steps were recorded on a Mac, so paths and port names in them are the Mac ones.

| | macOS (recorded) | Linux | Windows |
|---|---|---|---|
| TI's tools | `/Applications/ti`, or `~/ti` | `~/ti` (also searched: `/opt/ti`) | `C:\ti` (also searched: `%USERPROFILE%\ti`) |
| Serial port | `/dev/cu.usbmodem<serial>1` | `/dev/ttyACM0` (by name: `/dev/serial/by-id/*<serial>*-if00*`) | `COM<n>`, named "XDS110 Class Application/User UART" in Device Manager |
| Probe access | nothing to do | one udev rule, [how](../install-routes.md#linux-let-your-user-open-the-probe) | the XDS110 USB driver from UniFlash or CCStudio |

Your probe's serial on any system: `python3 tools/frl/frl.py detect`. Not run on a board under Linux or Windows. Everything else that differs: [the full table](../install-routes.md#your-computer).

### Wiring

The button is S2 on the board and needs no wire. The knob's outer pins go to 3.3 V and ground, and its middle pin to the analog pin. The LED goes from its pin through the resistor to ground. Serial output needs no wiring: it goes through the board's USB debugger at 115200 baud.

| Module pin | Board pin | What it is | Needed |
|---|---|---|---|
| Button S2 | onboard (PB21) | the board's S2 button; no wire needed | required |
| LED, long leg, through the resistor | J4 pin 40 (PB4) | PWM output | required |
| LED, short leg | J2 pin 20 (GND) | ground | required |
| Knob, middle pin (wiper) | J1 pin 2 (PA25) | analog input | required |
| Knob, outer pin 1 | J1 pin 1 (3V3) | power, 3.3 V only | required |
| Knob, outer pin 2 | J2 pin 20 (GND) | ground | required |

### Steps

1. **Bench.** With the USB cable unplugged, put the LED with its resistor and the knob on the breadboard and wire them as in the pin table. The button is S2 on the board, so it needs no wire.

   You should see: Two small circuits on the breadboard, each ending at the LaunchPad. Nothing is lit.

   If the LED never lights later, turn it around: the long leg goes to the resistor side.

2. **Terminal.** Build and flash the program. Plug the board into your computer with the USB cable first. The script is a bash script. Not run on Linux or Windows.

   ```text
   cd portability/hobby/button-knob-dim && ./build.sh --board mspm0g3507 --flash
   ```

   You should see: The build finishes and the flash reports done.

   If the build stops and names a missing tool, install that tool from the page it names and run the command again. If the flash cannot find the board, try another USB cable: a charge-only cable looks the same.

3. **Bench.** Press S2, the button on the board.

   You should see: The LED toggles on each press.

   If nothing happens, check that the LED's resistor leg is on J4 pin 40 and its other leg on ground. The pins are listed in `portability/hobby/button-knob-dim/PINS.md`.

4. **Bench.** Turn the knob slowly from one end to the other.

   You should see: The LED gets brighter as you turn one way and dimmer the other way. The serial port (115200 baud) prints a line like `adc=914 led=on duty=22` twice a second. To read the port, see "Where is the serial output on a Mac?" in `portability/hobby/FAQ.md`.

   If it only jumps between off and full, the middle pin is probably on a digital pin: check the pin table. Swapped outer pins only reverse the direction.

5. **Bench.** Open `portability/hobby/button-knob-dim/app.c` in a text editor. Change `PWM_PERIOD_US`, stop the knob at half brightness, or make S2 hold the LED on for two seconds. Run the command from step 2 after each change.

   You should see: The change shows within seconds of the flash.

   If the old behavior is still there, run the command from the build step again and wait for done. If it reports done and nothing changes, press the reset button on the board (NRST).

### Expected result

S2 toggles the LED and the knob sets its brightness from off to full. The PWM rate is 1 kHz by design.

### What this shows

- A knob, an LED and one resistor connect to a LaunchPad with five wires; the button is already on the board.
- Digital input, analog input and PWM output are three separate peripherals; this build uses each once.

### Limits

- That the program runs on this board: it builds for the LP-MSPM0G3507 and has run there only with nothing wired, where it printed its line twice a second. No press of S2, knob or LED has been tried.
- Any timing or brightness figure: those are measured at the first run.
- The LED is driven straight from a pin through 1 kOhm, about 1.5 mA by calculation. A standard pin of this chip is rated for 6 mA at most, and the kit's 220 Ohm resistor would sit at that limit.
- The pins are listed in the build folder's PINS.md, one table per board. Fixes for the problems named on this page are in `portability/hobby/FAQ.md`.

### Numbers and sources

| | Value | Source |
|---|---|---|
| Size on the LP-MSPM0G3507 | 3.2 kB flash of 128 kB, 712 B RAM of 32 kB (the linker reserves 512 B of the RAM for the stack) | `portability/hobby/README.md` |
| Size on the LP-MSPM0G3519 | 3.2 kB flash of 512 kB, 456 B RAM of 128 kB | `portability/hobby/README.md` |
| Size on the LP-MSPM0L1306 | 3.2 kB flash of 64 kB, 268 B RAM of 4 kB | `portability/hobby/README.md` |
| Build | MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS at -Os, SysConfig 1.28.0, built 2026-11-08 | `portability/hobby/README.md` |
