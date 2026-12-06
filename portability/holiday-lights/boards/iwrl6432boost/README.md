# Door approach output on the IWRL6432BOOST radar

One image for the radar board that raises one output pin (3.3 V inferred, not measured) while a person is close and coming toward the radar (someone walking up to a front door) and drops it when they are gone. No radio. The light box reads the pin as a plain active-high digital input, the same way it would read a hobby PIR sensor.

Terms: docs/vocab.md. A **chirp** is one frequency sweep of the radar; a **Doppler bin** is one speed slot in its result; a **point cloud** is the list of moving points it reports each frame; **clutter removal** drops the still things (walls); an **.appimage** is the boot image the radar loads. 1 kB = 1,024 bytes. Problems and fixes: [FAQ.md](../../FAQ.md).

**What ran.** The image was written to an IWRL6432BOOST on 2026-11-29 (a dry run first, then `WRITER RESULT OK len=262404 crc=0x44bd2434`), it boots and streams frames, and on 2026-11-30 it was wired to the light box at a front door, where a walk-up turned the door to the walk-up look. Console trips were seen at 1.0 to 2.2 m (uncontrolled walks; no measured walk; `data/results/iwrl6432boost.csv`, `holiday-lights-door-console-trips`). Replaying two recorded indoor walks of 2026-11-03 through `approach.c` raised the output at 3.30 m and 3.40 m, 1 to 2 s into the walk back (the recordings used the people-tracking chirp, not this image's). On 2026-12-05, written back to the same radar on a bench, it tripped 8 times in 9.5 minutes at 1.0 to 3.4 m by its own console, the light box logged every trip, and two of the trips were through the box's plastic lid held 1 to 2 cm in front of the antennas ([run record](../../measurements/door-radar-2026-12-05.md)).

**What did not hold.** The radar stopped triggering twice. On the bench its console went silent and a reset brought it back (its output pin had been wired to ground by mistake at the time); on the porch a later walk-up did not trigger though its LEDs were on. The cause is not known and no hour-long console log has been taken. Until it is, treat a USB replug as the recovery. There is no watchdog in this image.

## What it does

- Starts TI's presence demo (MMWAVE-L-SDK 05.05.04.02) with a radar chirp configuration built in, so it measures at power-up with no host. The build takes the SDK's own `TrackingClassification_HighBw_4Ant.cfg`. The image that ran at the door was built with a different configuration that is not in this repository (see Build).
- Once a frame (10 a second) `approach_frame()` in `approach_glue.c` hands that frame's points to `approach_step()` in `approach.c`, which has no driver calls and is tested on the host.
- The demo's own LED writes are removed in the work copy, so only `approach_glue.c` drives the pin.

## Build

```text
portability/holiday-lights/boards/iwrl6432boost/build.sh
```

Uses MMWAVE-L-SDK 05.05.04.02 (`ti/mmwave_l_sdk_05_05_04_02` in the home folder, or set `MMWAVE_L_SDK`), TI Arm Clang in `/Applications/ti` and SysConfig 1.28.0. It copies TI's demo into `out/iwrl6432boost/approach/` (git ignores `out/`), patches the copy and builds. It never flashes. The radar configuration is the SDK's `examples/mmw_demo/motion_and_presence_detection/profiles/xwrL64xx-evm/TrackingClassification_HighBw_4Ant.cfg` (100 ms frames, range 0.1 to 10 m), with its `baudRate` line left out so the console stays at 115200 baud, and `lowPowerCfg` set to 0 so the chip stays awake between frames. **Could work:** this image was written to the door radar on 2026-12-05 and boots and streams, but as built it does not work as a door sensor. Blocker: it raised its output only with a printed range of 0.0 m (three times, once at power-up), a seated person about 1 m away did not trip it, and it prints `Warning: Frame Time is not enough to transfer all the configured TLVs!!!` on every frame at 115200 baud ([run record](../../measurements/door-radar-2026-12-05.md)). The cause was not looked for, and the door image was written back. The image that ran at the door used a different configuration that is not in this repository (it followed a walker to about 5 m; speed step 0.67 m/s), and the thresholds below were tuned with it, so check them on a walk of your own. `APPROACH_CFG=<file>` builds with a radar CLI configuration of yours, used as it is. `APPROACH_QUIET=1` leaves out the console lines.

Result, 2026-12-04: the image is `out/iwrl6432boost/approach/approach.out` (ELF, 1.9 MB with debug info) and the build log is next to it (`approach.build.log`). With the SDK's configuration the boot image `out/iwrl6432boost/approach/approach.appimage` is 256.4 kB. Built with the configuration that ran (not in this repository, so this check cannot be repeated from it), it is 256.3 kB and byte for byte the image written on 2026-11-29 (`tiarmsize`: text 241,285, data 17,245, bss 544.2 kB). The boot image is made with TI's image tools in Docker (`portability/radar-family/build/rprc.sh` and `appimage.sh`, the scripts the radar family build uses). Docker must be running; otherwise the script stops after the `.out` and says so.

Host test, plain `cc`: `portability/holiday-lights/boards/iwrl6432boost/host/run.sh` prints `195 checks, 0 failed`. It covers a walk-up, a walk-away, someone passing sideways far out, noise frames, a frame gap, and the hold and release timing.

## The pin

**J2 pin 6 (DCA_LP_HOST_INTR_1)**, the radar chip's pad AV (ball J10), GPIO5.

Why this one:

- It is the pad the stock demo already drives as a plain output. TI's `example.syscfg` assigns `GPIO_LED` to `PAD_AV` with `pinDir = "OUTPUT"`, and the demo writes it high and low in `motion_detect.c`. The generated code of this build says `GPIO5 -> PAD_AV (J10)`, `PIN_MODE(0)`, `GPIO_LED_DIR = GPIO_DIRECTION_OUTPUT`, open drain off (push-pull), no pull resistor.
- `PAD_AV` has ball J10 in the SDK's device data (`tools/syscfg_deviceData/XWRL64XX/XWRL64XX.json`).
- A CC1407P radio on this board's J2 header used the same pad as its interrupt input, with its wire on J2 pin 6 (the radar's own sub-1 GHz work, `iwrl6432boost/cc1407p/README.md`, pin table: J2 pin 6, net DCA_LP_HOST_INTR_1, pad AV (J10), GPIO5). So the pad-to-J2-pin mapping was proven by wires, not only read from a schematic.
- J2 pin 6 is also J9 pin 16 on the underside (same net). Leave J9 pin 16 unconnected.

The other J2 pins were not used: pins 2 to 5 are McSPI A (CLK, MOSI, MISO, CS0) and the stock demo's I2C bus sits on the clock and chip-select pads (`iwrl6432boost/AGENTS.md`). Pin 6 is the only one the stock firmware drives as a GPIO output.

Wiring for the light box: radar J2 pin 6 to the light box's J2 pin 11 (PC16), and radar J2 pin 7 (GND, the end beside USB port J5) to the box's J3 pin 22 (GND). The box reads the pin on its own pull-down input (see "Idle level").

### Logic level: 3.3 V, not measured

- Same net, proven in use: the CC1407P radio ran on J2 pin 1 (VCC_3V3) with its SPI and interrupt lines connected straight to these pads with no level shifter (`iwrl6432boost/cc1407p/README.md`). A 3.3 V-powered CC1407P and these pads exchanged logic levels directly.
- Not found in any file read: a statement of the radar chip's I/O supply voltage on this pad, or a measured high level. 3.3 V is the inference from the two points above, and the box has read the pin as high on a trip. Meter J2 pin 6 against J2 pin 7 before connecting the box; nobody has taken that reading.

### Idle level

- After the demo's init: **low**. `motion_detect.c` writes the level low first and only then makes the pad an output, so it never shows a high. `approach_start()` writes low again. Checked in the patched source of the build.
- From power-on until that init, and through the boot loader: **unknown**. The generated pad setting has the pull resistor disabled, so the pad floats until the firmware configures it. The box's pull-down input covers it.
- PAD_AV is listed as DONT_PARK in the generated power config, so the pad is not parked. The config used has `lowPowerCfg 0`.

## Flash it

The image at the door was written over the radar's own debug probe with a writer program that is not in this repository. The route this repository carries is TI's `arprog_cmdline.py` (in the SDK's `tools/boot` folder) through the wrapper `iwrl6432boost/tools/flash_arprog.py`, which made 9 good writes of other images to this board on 2026-11-14; it was not run for this image.

```text
python3 iwrl6432boost/tools/flash_arprog.py <SDK>/tools/boot <the radar's first serial port> out/iwrl6432boost/approach/approach.appimage flash.log
```

Put the board in flashing mode first: S1 position 1 OFF, then press S2. Start the tool only after that; it ends with `FLASH_OK`. Then set S1 position 1 back ON and press S2 to start the image. No tool was found that reads the board's flash back, so the image the board holds cannot be saved first; TI's own presence demo images are in the SDK's `prebuilt_binaries` folder if you want one back.

## Decision and thresholds

All in `approach.h`, as `#define`s.

| Name | Value | Meaning |
|---|---|---|
| `APPROACH_NEAR_M` | 4.0 m | a point this close and moving toward the radar is a hit |
| `APPROACH_TOWARD_MPS` | 0.5 m/s | toward = Doppler at or below minus this (negative is toward, from the notes of an indoor walk test). With the configuration that ran the speed step was 0.67 m/s, so one Doppler bin was enough |
| `APPROACH_CLOSE_M` | 2.0 m | a point this close is a hit at any speed |
| `APPROACH_HIT_FRAMES` / `APPROACH_WINDOW_FRAMES` | 3 of 5 | hits needed in the latest frames; the output rises on the third hit |
| `APPROACH_HOLD_M` | 5.0 m | any point inside this keeps the output on |
| `APPROACH_RELEASE_MS` | 3000 ms | drops after this long with nothing inside the hold range (30 frames at 100 ms) |

Range is the x/y distance of a point. Several points in one frame are one hit. A missing frame counts as a frame with no hit.

## Console

The board's existing USB console (the radar's application port, 115200 baud) prints one line on each state change, with a blank line before it:

```text
near 1 r=2.3
near 0
```

`r` is the closest hit in meters. The demo's own console (the CLI) stays alive. The lines are written with the demo's own UART call, from the demo's output task; they can land between CLI text.

## What has not been shown

- **The cause of the two stalls.** See the top of this file.
- **The thresholds at a real door.** The 4.0 m and 5.0 m numbers are guesses within the range the chirp followed a walker indoors (1.0 m to 5.2 m). Console trips at the door were 1.0 to 2.2 m, none near 4 m, and the first walks had the board lying face up. One measured walk with the board upright is still to do.
- **The 3.3 V level and the pad's behavior at boot.** See "The pin".
- **Whether the pad's route to J2 pin 6 depends on the S1 switches.** The wires worked with the switches as shipped (positions 3 and 6 ON); the schematic was not read.
- **That the Doppler sign is negative toward the radar in this image.** Taken from notes of an indoor walk test of 2026-11-14 and consistent with the walk-ups that triggered; not measured separately.
- **A person standing still** at the door disappears from the point cloud (clutter removal is on), so the output drops 3.0 s after the last motion inside 5 m.
- **A box in front of the antenna.** Whether the radar sees through the light box's lid was not tested. Placement, aim, and false points from trees, rain or pets were not tested either.
