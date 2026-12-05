# Holiday light box on the LP-MSPM33C321A

The light box at a front door: it runs a 100-pixel 12 V string, takes signed commands over a sub-1 GHz radio from a gateway indoors, and switches to a walk-up look when a radar's output line goes high.

**What ran.** The `--radio-stacked` build ran at a front door on 2026-11-29 and, as the 25-mode image, on 2026-11-30: 100 pixels in `colors` on the string, the BP-CC1407P-9-FE plugged onto J5 to J8, status packets heard by the gateway, and Home Assistant commands confirmed by the box (`last_result ok`). On 2026-11-30 a radar board wired to J2 pin 11 (PC16) and J3 pin 22 (GND) turned the door to the walk-up look for 60 s on a walk-up. The measurements, with their limits, are in [../../measurements/door-box-2026-11-29.md](../../measurements/door-box-2026-11-29.md). The other two builds (`--no-audio`, and the default with the Audio pack) were built and not flashed.

**Three fixes found on the hardware (2026-11-29).** The radio's padded SPI writes are filled with 0x00 (`-DHB_PAD_BYTE=0x00` in `build.sh`; with 0xFF the CC1407P reported a CRC error on the persist-config frame and set-up failed). The radio interrupts wait while a pixel frame goes out (one landing mid-frame made the string flash every 10 s). A send waits for the running receive window to end (storing the receive command into a running slot gave INVALID_STATE on every send).

**Flashing.** A write of this image over OpenOCD stalled once and wedged the board (`data/recovery.json`); the image was written with the wait-for-debug script `mspm33c321a/tools/recover_restore.js` and read back. Back the board up first (`mspm33c321a/AGENTS.md`).

The build (`build.sh`) makes one image that runs 100 WS2811 pixels, plays light shows (and, with the Audio pack, the Jack-o'-Lantern Jukebox songs), takes signed commands over the radio, and reacts to an approach input. Every wire, with header pin and silkscreen label, is in [PINS.md](PINS.md).

## Three builds

| Build | Audio pack | Radio pack | Pixel data | Approach input | Radio reset, interrupt |
|---|---|---|---|---|---|
| **`./build.sh --radio-stacked`** (recommended since 2026-11-28; implies `--no-audio`) | none | plugged onto J5 to J8 | J2 pin 15 (PB8) | J2 pin 11 (PC16) | J8 pin 76 (PB3), J7 pin 63 (PA25) |
| `./build.sh --no-audio` | none; its four lines are removed from the pin setup | on jumpers to J5 and J6 | J7 pin 67 (PB22) | J5 pin 43 (PC10) | J6 pin 57 (PA28), J6 pin 51 (PA26) |
| `./build.sh` (no flag) | BOOSTXL-AUDIO fitted on header 1 | on jumpers to J5 and J6 | J7 pin 67 (PB22) | J5 pin 43 (PC10) | J6 pin 57 (PA28), J6 pin 51 (PA26) |

All three use the radio SPI on J5 pin 47 (PB18), J6 pin 55 (PB17) and J6 pin 54 (PB19), and chip select on J6 pin 58 (PA29). The pixel SPI also claims two pins that stay open: PB31 (J1 pin 7) and PB14 (J2 pin 14) in the stacked build, PB23 (J7 pin 68) and PB5 (J8 pin 78) in the other two. With `--no-audio`, `song <n>` and an approach run the light show only. The recordings are still linked in, so the size does not change. The first two were built and passed `tools/preflight_image.py` (SAFE, recorded 2026-11-28); only `--radio-stacked` has been flashed.

The approach input is a plain level: pull-down on, high for 60 ms means someone is near, low means nobody. A radar board (its output pin is J2 pin 6, see [../iwrl6432boost/README.md](../iwrl6432boost/README.md)) drives it; a PIR sensor with a 3.3 V output would fit too (not tried).

## What the image does

- **Lights.** The engine in `portability/holiday-lights/hl.c` (25 modes, the text commands of `hl_command`) drives 100 pixels in RGB order (`--pixels N` changes the count). Power-on state: mode `colors`, 100 pixels, order `rgb`, greet on.
- **Music (default build only).** The synth songs and recorded tracks of `portability/boosterpacks/audio/halloween` play on the BOOSTXL-AUDIO on header 1. In the two `--no-audio` builds the same tracks run as light shows with no sound. Tracks are numbered from 0: the four synth songs, then the five recordings (9 in all; the console prints the count). While a song or a show runs, the pixels show the song's light theme (`ba_lights.c`): the 8-color ring pattern repeated down the string, at twice the ring's brightness. When the song ends the string goes back to its mode.
- **Radio.** TI's CC1407P host driver on the `gfsk50` profile at 915 MHz, 10 dBm (the level the 2026-11-30 image sends; the signal readings were taken at -5 dBm), as `link/PROTOCOL.md` says. A status goes out every 10 s and at once after an accepted command or a change at the box. An event goes out three times, 150 ms apart. The node listens in 250 ms receive windows. Commands are checked by `hl_link_accept` (tag, nonce, counter) and then run.
- **Commands.** Engine lines (`mode snow`, `color ff8000`, `bright 60`, `on`, `off`, `next`, and so on) go to `hl_command`. The box's own lines are handled in `lightbox_logic.c`: `song <n>` (track n with its light show), `show <n>` (the light show only, no sound), `stop`, `greet on`, `greet off`. The same lines work on the console (UC12, backchannel serial port, 115200).
- **Approach.** The input level in the table above. The main loop turns each 60 ms-stable change into the lines `A 1` and `A 0` and hands them to the same approach logic that once read a radar's serial line (`lb_radar_byte` in `lightbox_logic.c`). A change from gone to near starts a song or its show when greet is on.
- **Walk-up look (builds without the Audio pack).** When the approach input goes high and the lights are on, the string switches to `candy` at once, saves the look it replaced and puts it back after 60 s (`GREET_MS`). Any command that arrives meanwhile cancels the restore, so a person's or the hub's choice wins. An everyday look that is also `candy` shows no change on a walk-up.
- **Buttons.** S2 (PC17) steps the mode; S1 (PA18) plays the next song (its light show only, in a `--no-audio` build).

## Pixel driver

`ba_ws2812.c` on the Audio pack side only encodes a frame for an SPI port (each pixel bit becomes three SPI bits, 1 = 110, 0 = 100); the Jukebox on this chip never sent a frame (`board_ring_send` is empty in `main_halloween.c`). The light box uses the engine's own encoder, `hl_ws2812.c`, which makes the same bytes in any color order, and sends them from SPI UC13_0 with `SPH = 1` (`SPI1.phase = "1"` in `lightbox.syscfg`; the generated code says `MOTO3_POL0_PHA1`). The bit rate is 80 MHz / ((1 + 14) x 2) = 2.667 MHz, so one SPI bit is 0.375 us: the setting that ran 100 pixels on the LP-MSPM0G3507 (`../mspm0g3507/README.md`). Hardware SPI was chosen over timed GPIO because the 16 kHz audio interrupt would break a timed waveform. The bytes are fed by the main loop, not by DMA. A frame of 100 pixels is 902 bytes, 2.7 ms.

## Build

```text
portability/holiday-lights/boards/mspm33c321a/build.sh
HL_LINK_KEY_FILE=<a file outside the repo with 16 raw bytes or 32 hex digits> portability/holiday-lights/boards/mspm33c321a/build.sh
```

It uses MSPM33 SDK 1.04.00.00, TI Arm Clang 5.1.1.LTS and SysConfig 1.28.0 (the same as the Jukebox build) and never flashes. The image is `out/mspm33c321a/holiday-lights/lightbox/gpio_toggle_output/ticlang/gpio_toggle_output.out`. With no key file the build uses the test key 00 01 .. 0f, prints a boxed warning, and the image prints a warning at power-on. `--pixels N` changes the count (1 to 200); the default is 100. Flags: `--pixels N`, `--no-audio`, `--radio-stacked`. Before flashing, back the board up and run the repo's preflight (`tools/preflight_image.py mspm33c321a <image>`), and check the wiring in PINS.md.

Host test of the box logic (command dispatch, approach lines, link command path), plain `cc`:

```text
portability/holiday-lights/boards/mspm33c321a/host/run.sh
```

It prints `52 checks, 0 failed`.

## Sizes (build of 2026-12-04, `--radio-stacked`, 100 pixels, 25 modes)

| What | Value | How |
|---|---|---|
| Flash | 956,768 of 1 MB (91 percent) | The linker's memory report (0xe9960 used). The five recordings are 870,000 of it, linked in although this build has no audio pack |
| RAM | 23,437 of 256.0 kB, of which 4,096 is the stack | The same report |

About 90 kB of flash is left. Dropping a recording frees 150 to 200 kB.

## What is real in the build

- **Real, compiled and linked:** the light engine, the pixel SPI, the Jukebox synth and recordings with the DAC8311 lines, the link code, the radio task, the radio's board layer, the approach input, the console, the buttons.
- **Host-tested:** `lightbox_logic.c` (the command dispatch, the approach logic and the link command path), 52 checks (`host/run.sh`). The three builds' pin settings are patched into `lightbox.syscfg` by `build.sh`.

## What has not been shown

- **The two jumper builds** (`--no-audio` and the default with the Audio pack) have not run on a board. Neither has any song with sound: the door box has no Audio pack.
- **The radio probe with nothing wired.** The image skips the radio when POCI reads high after chip select (the pin has a pull-up). With the pack fitted it finds the radio; the no-radio case was read from the driver's logic and not tried. A radio that answers and then stops mid-transfer can hold the main loop in a driver wait (TI's driver has loops with no time limit); the lights then freeze.
- **How long it runs without a restart.** No uptime log was kept. The longest run in the hub's records is 59 minutes, on 2026-11-30; the box was switched off afterward, and whether it had stopped by itself first is not known.
- **The pixel feed under audio load.** The 16 kHz audio interrupt can pause the polled pixel feed; harmless only if a pause stays well under the string's reset gap (about 50 us). The door build has no audio running, so this was not exercised.
- **A song's light show on 100 pixels.** The 8-color ring pattern repeated down a string was designed for 8 LEDs and has not been looked at on a string.
- **The nonce.** It is drawn from the cycle counter at power-on (not secret, only different each time).
- **Clock drift.** The 10 s status and the 3 events use the 1 kHz count from the audio tick; its drift is not measured.
- **The two buttons.** Each button's idle level is read at boot, as the Jukebox does; do not hold a button during power-up.

## Files

| File | What it is |
|---|---|
| `PINS.md` | Every wire, with header pin, silkscreen label and source |
| `lightbox.syscfg` | SysConfig for the default build: the Audio pack lines, buttons, console, pixel SPI, radio SPI and pins, approach input, radio timer. `build.sh` patches it for `--no-audio` and `--radio-stacked`. |
| `main_lightbox.c` | The app: audio tick, pixel frames, radio link, approach input, console, buttons |
| `lightbox_logic.c`, `.h` | Command dispatch, approach logic (`A 1` / `A 0` lines), link command path. No hardware |
| `lightbox_radio.c`, `.h` | The radio task on TI's driver |
| `hooks_mspm33c321a.c` | The eight functions the driver needs from a board |
| `build.sh` | The build and the three pin variants |
| `host/` | The host test of `lightbox_logic.c` |
