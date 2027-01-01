# Which hobby-kit builds run on the LP-MSPM0G3519, LP-MSPM0G3507 and LP-MSPM0L1306?

> **Not in this repository:** `portability/hobby/build_all.sh`, `portability/hobby/gen_boards.py`. The steps on this page that use them will not run from a clone.

All six build for all three LaunchPad kits from the same `app.c`. Three have run on a board: builds 1 and 2 on an LP-MSPM0G3519, build 5 (servos) on an LP-MSPM0G3507. Build 3 ran on both G boards with no sensor fitted and printed `dist=none`, as it should with no echo. Builds 3, 4 and 6 are built, and their logic passes on the computer, but they have not run on their parts.

The six are small programs of the kind hobby kits teach: a dimmer, LED games, a parking sensor, a weather station, a servo pan-and-tilt and a motion alarm.

Only the pins and the SysConfig file differ per board, and a script writes both from one table. The evidence for every run is in RESULTS.md; errors and fixes are in FAQ.md. Layout and idea follow [../three-ways/README.md](../three-ways/README.md).

Terms: [docs/vocab.md](../../docs/vocab.md). **Glue** is the code that connects `app.c` to one board's drivers. **SysConfig** is TI's tool that writes a chip's pin and clock setup. **PWM** is pulse-width modulation, a pin that switches on and off fast so its average level, or a servo's angle, can be set. **frl** is this repo's board tool (`tools/frl/frl.py`): it backs up, writes and checks a board's flash. The **backchannel** serial port is the UART the LaunchPad kit's probe passes to the computer over USB. An **open-drain** pin can only pull low; a resistor to 3V3 makes the high level. Run the `frl` commands from the repository root. 1 kB = 1,024 bytes. Built 2026-11-08 with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS `-Os` and SysConfig 1.28.0, on an Intel Mac.

## Quick start

You need the MSPM0 SDK, TI Arm Clang (it comes with CCStudio) and SysConfig; `python3 tools/frl/frl.py doctor --board mspm0g3507` names any that are missing, with its download. Then:

```bash
cd portability/hobby/button-knob-dim && ./build.sh --board mspm0g3507 --flash
```

Every build folder has the same `build.sh --board <mspm0g3507|mspm0g3519|mspm0l1306> [--flash] [--probe <serial>]`. `--board` is required. It builds, and with `--flash` it replaces the program on the board: it backs up the old one first, then writes and checks the flash through frl. One LaunchPad on USB needs no `--probe`; with more, `python3 tools/frl/frl.py detect` lists their serials. Pins are in each build's `PINS.md`.

Tested status:

- 1 button-knob-dim: LP-MSPM0G3519 ran it and its pins and timer were checked through the debugger; no one saw the LED, and S2 and the potentiometer were not exercised. An LP-MSPM0G3507 ran it with nothing wired (2026-12-13) and printed its line twice a second. LP-MSPM0L1306 built only.
- 2 led-sequences: LP-MSPM0G3519 ran it and its LED pins, serial lines and buzzer timer were checked through the debugger; no one saw the LEDs, and no button was pressed. Other boards built only.
- 3 parking-sensor: on an LP-MSPM0G3519 and an LP-MSPM0G3507 with no sensor fitted (2026-12-13) it printed `dist=none` ten times a second and never a distance. No distance has been measured and no beep heard; that logic passes on the host. LP-MSPM0L1306 built only.
- 4 weather-station: built only on all three boards; logic passes on the host.
- 5 servo-pantilt: on an LP-MSPM0G3507 (2026-11-29) the program with knobs (`KNOBS` 1) ran and printed its pulse widths, and both servos swept smoothly under a separate test program with the same sweep (that program is not in this folder). No knob was fitted, so a servo following a knob was not seen; the `KNOBS` 0 build is not flashed yet.
- 6 pir-alarm: built only on all three boards; logic passes on the host.

## The six builds

| # | Folder | What it does | Parts | Pins |
|---|---|---|---|---|
| 1 | `button-knob-dim/` | A button toggles an LED, a potentiometer sets its brightness through 1 kHz PWM, and the ADC value goes out on the serial port twice a second (`adc=914 led=on duty=22`). | LED and 1 kOhm (the LP-MSPM0G3519 has LED2 green on the same pin), 10 kOhm potentiometer, the board's S2 button | [PINS.md](button-knob-dim/PINS.md) |
| 2 | `led-sequences/` | Three programs in a loop: a traffic light on three LEDs (red 3 s, green 3 s, yellow 1 s), a reaction game on two buttons (wait 2 to 5 s, green lights, the first press wins and its time prints in ms, an early press is a foul), and a 14-note melody on a passive buzzer. Every step prints a line. | Red, yellow, green LEDs, one button plus S2, passive buzzer | |
| 3 | `parking-sensor/` | RCWL-1601 (HC-SR04 protocol, 3.3 V): a 12 us trigger, the echo pulse timed on the free-running SysTick counter, distance in cm = echo us / 58 printed at 10 Hz (`dist=34 cm`). A buzzer beeps faster as the object comes closer: 40 ms beeps, gap 60 ms + 5 ms per cm, silent beyond 100 cm. | RCWL-1601, passive buzzer with 1 kOhm in series | [PINS.md](parking-sensor/PINS.md) |
| 4 | `weather-station/` | DHT11 one-wire read every 2 s, shown on an SSD1306 128x64 OLED with u8g2 in page mode (a 128-byte buffer) over a bit-banged I2C, and printed (`temp=23 C humidity=45 %`). | DHT11 module, SSD1306 OLED at 0x3C | |
| 5 | `servo-pantilt/` | Servo 1 follows potentiometer 1 and servo 2 follows potentiometer 2: 50 Hz, 1.0 to 2.0 ms pulse. Wire servo 1 first; the program drives both channels. | Two SG90 servos, two 10 kOhm potentiometers | |
| 6 | `pir-alarm/` | HC-SR501 on an input: each new motion adds one to a count on a four-digit TM1637 display, beeps 200 ms and prints a line. 30 s warm-up first (dashes on the display). Our own 30-line TM1637 driver in `app.c`. | HC-SR501, TM1637 display, passive buzzer | |

Every `PINS.md` lists, for each of the three boards, the function, the signal, the pin as "J2 pin 14 (PB7)" and the wiring note. They are written by `gen_boards.py` from the same table the firmware is built from, so a pin in a document cannot differ from a pin in the firmware. The pins were chosen from each board's SDK board file and checked against the debug, backchannel serial, LED and sensor pins. Header positions match across the boards where the chips allow: buzzer J2 pin 14, second button J2 pin 15, PIR J2 pin 12, DHT J1 pin 7, potentiometers J1 pins 2 and 6, servos J4 pins 40 and 39, OLED J1 pins 9 and 10.

No pin used is a debug pin or a backchannel serial pin. The LP-MSPM0L1306 has its debug clock on J2 pin 13 (PA20, SWCLK), which is why its PIR sits on J2 pin 12.

## Layout

| Path | What |
|---|---|
| `common/hobby.h` | The portable layer: `hb_init`, `hb_us`, `hb_ms`, `hb_delay_*`, `hb_out`, `hb_in`, `hb_od` (pull a line low or let it go), `hb_adc`, `hb_pwm`, `hb_pwm_off`, `hb_puts`, `hb_printf`. Each `app.c` includes only this and `stdint.h` (build 4 adds `u8g2.h`). |
| `common/hobby_text.c` | A 100-line `printf` (`%u %d %s %c`, width and zero fill), no floating point or heap. |
| `driverlib/glue_dl.c` | The one glue file for the three boards, on TI DriverLib, bare metal. Time is SysTick free-running at the CPU clock. |
| `driverlib/build.sh` | Clean build for one build and one board. |
| `<build>/app.c` | The program. Build 4 also has `oled.c` (the two u8g2 callbacks). |
| `<build>/boards/<id>/` | `<build>.syscfg` and `hobby_pins.h`, both generated. |
| `<build>/PINS.md` | The pin table, generated. |
| `gen_boards.py` | The pin table and the generator. `--check` fails when a committed file is stale. |
| `host/` | Host tests of each app's logic against a fake hardware layer with a simulated clock (`run_host_tests.sh`). |
| `tools/` | `sizes.py` (flash and RAM from a linker map), `g3519_check.py` and `g3519_flash_test.sh` (the flash test). |
| `maps/` | The linker maps the sizes below come from. |

The u8g2 library is [../../third-party/u8g2/](../../third-party/u8g2/SOURCE.md), tag 2.37.1, two-clause BSD, with the two fonts it already carries; build 4 compiles its core and SSD1306 files and sets the display up in `oled.c` instead of `u8g2_d_setup.c`, which would pull in every display driver. The RCWL-1601 timing, the DHT11 read and the TM1637 driver are written here; no kit vendor's sample code is used, so every file here carries this repo's license or u8g2's.

## Build

```bash
portability/hobby/build_all.sh                                    # gen check, host tests, all 18 builds, size table; about 3 minutes
portability/hobby/driverlib/build.sh button-knob-dim mspm0g3519    # one build for one board
python3 portability/hobby/gen_boards.py                            # rewrite the SysConfig files, pin headers and PINS.md from the table
```

The image is `build/<build>-<board>/hobby.out` (git-ignored). Boards: `mspm0g3519`, `mspm0g3507`, `mspm0l1306`.

## Flash

`build.sh --flash` above is the normal route. The same steps by hand, through frl, with your own probe serial (`python3 tools/frl/frl.py detect` lists it); `lock.py` keeps two programs from using one probe at once:

```bash
python3 tools/preflight_image.py mspm0g3519 portability/hobby/build/button-knob-dim-mspm0g3519/hobby.out
python3 tools/frl/lock.py exec --serial <probe serial> -- python3 tools/frl/frl.py backup --board mspm0g3519 --probe <probe serial>
python3 tools/frl/lock.py exec --serial <probe serial> -- python3 tools/frl/frl.py flash --board mspm0g3519 --image portability/hobby/build/button-knob-dim-mspm0g3519/hobby.out --probe <probe serial>
```

Serial is 115200 8N1 on the probe's first port, `/dev/cu.usbmodem<probe serial>1` on a Mac. Put the backup back with `python3 tools/frl/frl.py restore <backup folder>`; it reads the flash back and compares, and frl prints the backup folder when it makes one. The flash test that ran on the LP-MSPM0G3519 (backup, two builds, restore) is `tools/g3519_flash_test.sh` in this folder; it names the lab's probe, so change its serial line before running it.

## Sizes

Flash and RAM are the "used" column of the linker map's memory table (`maps/<build>-<board>.map`, read by `python3 tools/sizes.py --table`). RAM includes the stack the linker file reserves (512 bytes on the LP-MSPM0G3507, 256 on the other two) and, on builds with PWM, SysConfig's timer backup record (188 bytes for the one PWM timer of build 1 on the LP-MSPM0G3519, read from its map). No build writes the chip's boot settings areas (0 bytes in `BCR_CONFIG` and `BSL_CONFIG` in all 18 maps), so none can lock the debug port.

| Build, bytes | G3519 flash | G3519 RAM | G3507 flash | G3507 RAM | L1306 flash | L1306 RAM |
|---|--:|--:|--:|--:|--:|--:|
| 1 button-knob-dim | 3,288 | 456 | 3,272 | 712 | 3,232 | 268 |
| 2 led-sequences | 3,840 | 272 | 3,824 | 528 | 3,800 | 272 |
| 3 parking-sensor | 3,224 | 268 | 3,224 | 524 | 3,192 | 268 |
| 4 weather-station | 8,152 | 545 | 8,128 | 801 | 8,104 | 545 |
| 5 servo-pantilt | 3,080 | 456 | 3,064 | 712 | 3,032 | 268 |
| 6 pir-alarm | 3,496 | 268 | 3,488 | 524 | 3,456 | 268 |

The chips have 512, 128 and 64 kB of flash and 128, 32 and 4 kB of RAM. The biggest build (the OLED one, with u8g2 and a font) uses about 8 kB of flash and 0.5 kB of RAM, so all six fit the LP-MSPM0L1306.

## Limits

- Builds 1, 2 and 5 ran on a board; no one watched the LEDs on 1 and 2, and no knob was fitted on 5. Builds 3, 4 and 6 are built and checked against a fake hardware layer on the computer (`host/`), not on their parts, so their timing on the chip is untested.
- The ADC reads against the supply (VDDA, the analog supply, about 3.3 V), not the internal reference, so a potentiometer between 3V3 and ground uses the full range.
- `hb_us` and `hb_ms` need a call at least every 0.5 s and wrap after 71 minutes; the apps call them far more often. SysTick runs at the CPU clock (32 MHz here).
- The DHT11 read is timed with busy waits and no interrupts are enabled in these programs. Use a DHT11 module with its pull-up, or add 4.7 to 10 kOhm to 3V3.
- On the LP-MSPM0L1306 the OLED's lines are PA0 and PA1, which can only pull low (open-drain) and have no internal pull-up: remove jumper J2 (LED1 is on PA0), and put J9 and J10 to the 3V side or rely on the module's own pull-ups. Not run on the board (FAQ).
- The passive buzzer is driven at 50 percent duty on a timer pin; an active buzzer also works but ignores the melody's pitches.
