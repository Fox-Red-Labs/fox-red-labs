# Front-door holiday lights, run from Home Assistant

An LP-MSPM33C321A with a radio pack runs a 100-pixel string at a door from Home Assistant, and a radar changes the look on a walk-up. A change on the phone reaches the string in about 1 to 3 s.

The page: [site/project-holiday-lights-box.html](../../site/project-holiday-lights-box.html). This file is its text. Terms: [vocabulary](../vocab.md).

<!-- generated from site/data/projects.json by tools/render_build_md.py; edit the data, not this file -->

## The door box on an LP-MSPM33C321A, with a gateway, a hub and a radar

A box with a radio pack and a 100-pixel string; a gateway and hub indoors; a radar for the walk-up look. Built from a Mac.

Status: Works. Boards: mspm33c321a.

Folders this version uses (in a sparse clone, fetch them first, then read `portability/holiday-lights/AGENTS.md`):

```bash
git sparse-checkout add portability/holiday-lights portability/cc1407p-host portability/boosterpacks/audio third-party/ti-cc140xp-host mspm33c321a cc1354p10 iwrl6432boost portability/radar-family tools mac-setup data docs
```

### Parts

| Part | Quantity | What it is for |
|---|---|---|
| LP-MSPM33C321A LaunchPad development kit | 1 | the box's brain: runs the engine, the pixel SPI and the radio driver |
| BP-CC1407P-9-FE sub-1 GHz radio BoosterPack plug-in module | 1 | the box's radio: plugs straight onto header 2 (J5 to J8) |
| LP-CC1354P10-1 LaunchPad development kit | 1 | the gateway on the indoor computer's USB |
| 12 V WS2811 pixel string, 100 pixels in all (two 50-pixel strings were used) | 1 | the lights; three wires: +12 V, data, ground |
| 12 V power supply for the string | 1 | powers the string only, never the LaunchPad; size it from your string's tag (2.1 A at the 50 percent cap for 100 pixels, from the tags) |
| Resistor, 220 to 470 ohm | 1 | in the string's data wire next to the board |
| A weatherproof box, strain relief and ties | 1 | holds the board outdoors; what suits your door is your call (not tested here) |
| IWRL6432BOOST 60 GHz mmWave radar evaluation module | 1 | optional: the door radar that makes the walk-up look |
| A computer that stays on, with a USB port and Home Assistant with an MQTT broker | 1 | runs the hub and talks to Home Assistant |

### Before you start

- A Mac with the MSPM33 SDK 1.04.00.00, TI Arm Clang 5.1.1.LTS and SysConfig 1.28.0 in the default `/Applications/ti` folders, and CCStudio 21.0.1 (its scripting tool writes the image). The build and the host tests were run on an Apple silicon Mac with macOS 26.5.1 on 2026-12-04; the flash route is the one that wrote the box. Python 3.12 or newer and a C compiler (`cc`) for the host tests.
- For the gateway: TI's SimpleLink CC13xx CC26xx SDK 8.33.00.16 from TI's installer (it carries the built libraries), in its default folder or named in `FRL_F2_SDK`, and TI's DSLite (it comes with UniFlash and with CCStudio).
- For the optional radar step: TI's MMWAVE-L-SDK 05.05.04.02 in `ti/mmwave_l_sdk_05_05_04_02` in your home folder (or named in `MMWAVE_L_SDK`), and Docker running.
- The code is in this repository: `git clone --depth 1 --filter=blob:none --sparse https://github.com/Fox-Red-Labs/fox-red-labs.git`, then `cd fox-red-labs` and `git sparse-checkout add portability/holiday-lights portability/cc1407p-host portability/boosterpacks/audio third-party/ti-cc140xp-host mspm33c321a cc1354p10 iwrl6432boost portability/radar-family tools mac-setup data docs`. Every command on this page runs from that folder.
- Your board's probe serial in the target file: copy the connection file `mspm33c321a/MSPM33C321A_*.ccxml` to `mspm33c321a/MSPM33C321A_<serial>.ccxml` and put your probe serial in place of every serial inside the copy (`xdsdfu -e` lists it).
- The board ships with a demo in its flash. Back it up before the first write (step 5).

On Linux or Windows: the steps were recorded on a Mac, so paths and port names in them are the Mac ones.

| | macOS (recorded) | Linux | Windows |
|---|---|---|---|
| TI's tools | `/Applications/ti`, or `~/ti` | `~/ti` (also searched: `/opt/ti`) | `C:\ti` (also searched: `%USERPROFILE%\ti`) |
| Serial port | `/dev/cu.usbmodem<serial>1` | `/dev/ttyACM0` (by name: `/dev/serial/by-id/*<serial>*-if00*`) | `COM<n>`, named "XDS110 Class Application/User UART" in Device Manager |
| Probe access | nothing to do | one udev rule, [how](../install-routes.md#linux-let-your-user-open-the-probe) | the XDS110 USB driver from UniFlash or CCStudio |

Your probe's serial on any system: `python3 tools/frl/frl.py detect`. Not run on a board under Linux or Windows. Everything else that differs: [the full table](../install-routes.md#your-computer).

### Wiring

Header 2 is J5 to J8 (the board prints its pins as 41 to 80). The pack carries its own SPI wires on header 2's pins, so it needs none. The pixel data and ground land on the same pins the LP-MSPM0G3507 used for this string. The 12 V supply and the radar's USB power are separate supplies: tie their grounds to the LaunchPad kit's ground, never their power.

| Module pin | Board pin | What it is | Needed |
|---|---|---|---|
| BP-CC1407P-9-FE, plugged on (pin 1 on J5 pin 41 (3V3)) | J5 to J8 (header 2) | radio SPI on J5 pin 47 (PB18), J6 pin 55 (PB17), J6 pin 54 (PB19), J6 pin 58 (PA29); reset on J8 pin 76 (PB3); interrupt on J7 pin 63 (PA25); no wires | required |
| String data, through the resistor | J2 pin 15 (PB8) | pixel data, SPI at 3.3 V | required |
| String ground, supply minus, one common point | J2 pin 20 (GND) | ground for the data wire | required |
| String +12 V | 12 V supply only | never to a LaunchPad pin | required |
| Radar J2 pin 6 (DCA_LP_HOST_INTR_1) | J2 pin 11 (PC16) | approach input, pull-down on, high means someone is near | optional |
| Radar J2 pin 7 (GND) | J3 pin 22 (GND) | ground for the approach line | optional |

### Steps

1. **Terminal.** These need no board and no radio. They build the engine, the packet code, the box's command logic and the radar's decision code with `cc`, and run the hub's unit tests.

   ```text
   bash portability/holiday-lights/host/run.sh
   bash portability/holiday-lights/link/host/run.sh
   bash portability/holiday-lights/boards/mspm33c321a/host/run.sh
   bash portability/holiday-lights/boards/iwrl6432boost/host/run.sh
   python3 portability/holiday-lights/hub/test_hub.py
   ```

   You should see: Lines ending `2280376 checks, 0 failed`, `49 checks, 0 failed`, `93 checks, 0 failed`, `52 checks, 0 failed`, `195 checks, 0 failed`, and `Ran 42 tests` then `OK`.

   If a script says `cc: command not found`, install the Xcode command line tools (`xcode-select --install`).

2. **Terminal.** The key is 16 random bytes as 32 hex digits. The box takes it at build time and the hub reads it from the same file. Never commit it.

   ```text
   mkdir -p ~/.config/holiday-lights
   python3 -c "import secrets; print(secrets.token_hex(16))" > ~/.config/holiday-lights/link.key
   chmod 600 ~/.config/holiday-lights/link.key
   ```

   You should see: The file holds one line of 32 hex digits.

   Without a key file the build uses the public test key 00 01 .. 0f, prints a boxed warning, and the image prints a warning of its own at power-on: anyone with a radio could then command the box.

3. **Terminal.** The script copies TI's SDK example as a frame, adds the engine, the radio driver and the link code, patches the pin setup for the plugged-on radio, and builds. It never flashes.

   ```text
   HL_LINK_KEY_FILE=~/.config/holiday-lights/link.key bash portability/holiday-lights/boards/mspm33c321a/build.sh --radio-stacked
   ```

   You should see: The last lines are `built .../out/mspm33c321a/holiday-lights/lightbox/gpio_toggle_output/ticlang/gpio_toggle_output.out` and a size table; the flash use is 934.3 kB, 91 percent of the 1 MB flash (the build of 2026-12-04, not the image at the door).

   If it stops with exit code 2, the script did not find the MSPM33 SDK or TI Arm Clang in the default `/Applications/ti` folders. `--pixels N` changes the 100-pixel default (up to 200).

4. **Bench.** Unplug USB. Press the BP-CC1407P-9-FE straight onto header 2 (J5 to J8), its pin 1 (3V3) on J5 pin 41 (3V3), and screw the 915 MHz antenna on before power. Wire the string by the wiring table: data from J2 pin 15 (PB8) through the resistor, ground from J2 pin 20 (GND) joined to the supply's minus and the string's ground at one point. The supply's +12 V goes to the string only. Away from the bench, the LaunchPad still takes 5 V on its USB-C port: from a 12 V to 5 V USB converter fed by the same 12 V supply, or from a USB power bank. At the door it was one of these; which one on 2026-12-05 was not recorded.

   You should see: The pack sits flat on header 2 with nothing between it and the board; the only wires on the LaunchPad are the data wire on J2 pin 15 and the ground wire on J2 pin 20.

   A radio transmitting with no antenna can damage the pack: fit the antenna first. Meter the supply's +12 V against the board's ground before the first power-on: it must not reach any LaunchPad pin. The pack is the 915 MHz variant for the Americas (902 to 928 MHz); check your region's band and power limit before powering the radio.

5. **Terminal.** Plug the LaunchPad kit's USB-C into the Mac. Back up its flash, check that the image never puts the chip to sleep, convert it to a binary and write it with the wait-for-debug script (OpenOCD, the open-source flashing tool, stalled on an image this size once; this route recovered it). Use the target file from the prerequisites.

   ```text
   python3 tools/frl/frl.py backup --board mspm33c321a --probe <serial>
   IMG=out/mspm33c321a/holiday-lights/lightbox/gpio_toggle_output/ticlang/gpio_toggle_output.out
   python3 tools/preflight_image.py mspm33c321a $IMG
   /Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS/bin/tiarmobjcopy -O binary $IMG /tmp/box.bin
   /Applications/ti/ccs2101/ccs/scripting/run.sh mspm33c321a/tools/recover_restore.js mspm33c321a/MSPM33C321A_<serial>.ccxml /tmp/box.bin /tmp/readback.bin write
   python3 tools/frl/frl.py verify-image --board mspm33c321a --image $IMG --probe <serial>
   ```

   You should see: The preflight prints `SAFE`, the script prints `loaded in ... s` and the read-back, and the verify matches.

   If the board stops answering after a cut-off write, the same script with a saved image brings it back without a mass erase (`mspm33c321a/AGENTS.md`). This sequence is copied from the script that flashed the door box and was not re-run for this page.

6. **Bench.** Unplug and replug USB, then switch the 12 V supply on.

   You should see: The string runs the drifting-colors look, a slow shift of colors with a twinkle, from the first power-on. The serial console (the board's backchannel port, 115200) shows no TEST LINK KEY warning when the key file was used.

   If the pixels show a still rainbow, the SPI clock phase is wrong: it must be 1 (`SPI1.phase` in `lightbox.syscfg`). If a pixel shows the wrong color, the string's color order differs: change `order` (`rgb` is the default).

7. **Terminal.** The hub has a simulated box and gateway, so you can see the commands, the retries and the Home Assistant device before the gateway exists.

   ```text
   python3 portability/holiday-lights/hub/lights_hub.py --simulate
   ```

   You should see: The hub prints a scripted list of commands, each signed and confirmed by the simulated box, and what the box ran.

   With `--mqtt <broker>` it also publishes a second device, Holiday lights (simulated), to your Home Assistant; `--seconds 60` stops it.

8. **Terminal.** The gateway is TI's `rfPacketRx` example with one file replaced. It passes packets between the radio and USB and holds no key. Back the board up, build, write main flash from address 0 with TI's DSLite, then start the program. `<ccxml>` is a copy of `cc1354p10/CC1354P10.ccxml` with your probe's serial in it; `xds110reset` comes with CCStudio, in its `ccs_base/common/uscif/xds110/` folder (the path below is CCStudio 21.0.1's).

   ```text
   python3 tools/frl/frl.py backup --board cc1354p10 --probe <serial>
   bash portability/holiday-lights/gateway/build.sh
   "$(python3 tools/frl/toolpath.py dslite)" flash -c <ccxml> -e -f -v out/cc1354p10/holiday-lights-gateway/lights_gateway_main.bin,0x0
   /Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xds110reset -s <serial>
   ```

   You should see: The build ends `built ... lights_gateway_main.bin (31972 bytes of main flash)` and DSLite ends `Success`. After the reset the board's first serial port (115200) prints `lights gateway: CC1354P10 listening at 915 MHz, 50 kbps 2-GFSK, sync 0x930B51DE`, then a `count` line about every 14 s.

   If the build says `Not installed: f2_sdk`, install the SDK or set `FRL_F2_SDK=<its folder>`. If the serial port stays silent after the write, the program was not started: run `xds110reset`. The build, the write and the reset were run on 2026-12-04 on the gateway board in the house; its backup was an earlier one, not this command.

9. **Terminal.** Plug the gateway into the computer that stays on and start the hub with the same key file the box was built with.

   ```text
   python3 portability/holiday-lights/hub/lights_hub.py --port <the gateway's serial port> --key-file ~/.config/holiday-lights/link.key --mqtt <broker host> --modes 25
   ```

   You should see: A device named Holiday lights appears in Home Assistant (MQTT discovery). A change on the phone reaches the string in about 1 to 3 s.

   A lost command shows as lost in the hub log; the hub signs it again up to three times. The gateway sends at 10 dBm (`GW_TX_DBM`) and the box also sends at 10 dBm; check your region's power limit before going higher. Home Assistant needs its MQTT integration connected to the same broker (with a login, set `MQTT_USER` and `MQTT_PASSWORD` before starting the hub). The hub needs `python3 -m pip install pyserial` for a real serial port. Problems and fixes: [the project FAQ](https://github.com/Fox-Red-Labs/fox-red-labs/blob/main/portability/holiday-lights/FAQ.md); radar fixes: [the radar README](https://github.com/Fox-Red-Labs/fox-red-labs/blob/main/portability/holiday-lights/boards/iwrl6432boost/README.md). This step ran on 2026-11-29 and 2026-11-30 with an earlier build of the gateway; the build from step 8 was checked on its serial port and on 2026-12-05 it heard the box (see the limits).

10. **Bench.** Build the radar image with the SDK's own radar configuration (it takes MMWAVE-L-SDK 05.05.04.02 and Docker): `bash portability/holiday-lights/boards/iwrl6432boost/build.sh`. Write it to the radar by the route in `portability/holiday-lights/boards/iwrl6432boost/README.md`. Then wire radar J2 pin 6 (DCA_LP_HOST_INTR_1) to the box's J2 pin 11 (PC16), and radar J2 pin 7 (GND) to the box's J3 pin 22 (GND). Before you connect the box, meter radar J2 pin 6 against J2 pin 7: it should read 3.3 V with someone walking up and 0 V otherwise (nobody has metered this board's pin; 3.3 V is inferred). The radar needs its own 5 V supply and a micro-USB cable at the door.

   You should see: The build ends with a size table and a line listing `approach.appimage`. On a walk toward the radar its console prints `near 1 r=<range in m>` and the box's console prints `APPROACH near`; the string switches to the walk-up look (candy cane) for 60 s, then the look from before comes back. When the person leaves, the box prints `APPROACH gone`.

   If the build says `no running Docker`, start Docker and run it again. If walk-ups do not trigger, read the radar's console: if it prints `Warning: Frame Time is not enough to transfer all the configured TLVs!!!` on every frame and trips only at a printed range of 0.0 m, the image was built with the SDK's configuration (`APPROACH_CFG=sdk`); rebuild with the default `door.cfg`. If the radar stops triggering, replug its USB: that brought it back both times it stopped early on. The cause is unknown (see the limits). The everyday look must differ from the walk-up look, or a walk-up shows nothing.

### Expected result

After the build and flash, the string at the box runs a drifting-colors look on its own; the hub, with the gateway on USB, shows the box in Home Assistant, and a change on the phone reaches the string in about 1 to 3 s. With the radar wired, a walk-up switches the string to the walk-up look for 60 s, then the look from before comes back.

### What this shows

- One LaunchPad pin, J2 pin 15 (PB8), drives 100 pixels of a 12 V WS2811 string with no level shifter. On an LP-MSPM0G3507 with the same strings, 240 frames over 60 s of solid red showed no off-color pixel; the M33 was not measured that way.
- A sub-1 GHz link from a CC1407P pack to a CC1354P10 gateway carries the box's status from the door to the house and signed commands back: 0 of 20 one-a-second commands lost with the gateway at 10 dBm, 2 of 21 at -5 dBm, one door, a small test (the box was still at -5 dBm).
- A 60 GHz radar's output line, read as one plain input, is enough to switch the string for a walk-up; it worked at the door (see the limits).
- One light engine in plain C runs on this board, on an LP-MSPM0G3507 and, built only, on an LP-EM-CC35X1 (`portability/holiday-lights/README.md`).

### Limits

- How long the box runs without a restart. No uptime test was run (see the limits).
- The snow look, the score flash and the dusk automations of the home setup were drafted for Home Assistant (`hub/homeassistant/`); no record of them working is kept in this repository.
- How the string behaves in cold, rain or snow, and whether the closed box blocks the radar (two bench trips at 1.9 and 2.2 m with the lid held 1 to 2 cm in front of the antennas are the only test).
- The box restarted 15 times on the porch on 2026-12-05. The hub's log shows them from 14:34 to 14:56 (the line `node restarted (new nonce)`; the nonce is a number the box picks at power-on) and two `off` commands lost in that time (`lost (no confirmation after 3 tries)`). From 14:56 to the log's last line at 20:13, 5 h 17 min, it shows none; nobody watched the box. The cause is not found and what changed at 14:56 is not known. On the porch the board took 5 V from a 12 V to 5 V USB converter in the box or from a USB power bank (one shows in the 2026-11-30 photo); which one that afternoon was not recorded. By the firmware's design (no watchdog, no self-reset), each restart is a power loss or a reset at the board, so the power is one suspect, not tested. A 30-minute bench run on USB power with no restart is too short to compare.
- Early on the radar stopped triggering twice: its console went silent on the bench, and a later walk-up on the porch did not trigger though its LEDs were on. A USB replug brought it back. During the bench stall the radar's output pin was wired to ground by mistake; the porch stall had no such wire. No cause was recorded for either. After its door image was written back on 2026-12-05 it has triggered reliably in daily use. That is the builder's report of daily use; the only logged run since is that day's 9.5-minute bench check (8 trips), and no hour-long console log has been taken. There is no watchdog in the image.
- Radar range seen: 1.0 to 2.2 m at the door on 2026-11-30, from uncontrolled walks, some with the board lying face up, and 1.0 to 3.4 m on the bench on 2026-12-05 (8 trips), as printed by the radar. The image's own limit is 4.0 m; the farthest trip seen was 3.4 m. No walk was measured with a tape.
- The link at the door is weak: about -86 to -90 dBm at the gateway with the box at -5 dBm over the first hour. The cause was not found; suspected the radio environment, not separated. The box now sends at 10 dBm and the signal was not read again. A change takes about 1 to 3 s (watched, not timed), and a lost command shows as lost in the hub log.
- The radar's output level was not measured; the box read it as high on a trip, and 3.3 V is inferred.
- The gateway image built from this repository was written to the gateway on 2026-12-04 and checked on its serial port: the banner, bad lines refused, 15-byte and 54-byte commands sent. On 2026-12-05 it heard the box, and Home Assistant commands sent through it were confirmed by the box.
- The radar image builds with the configuration that ran at the door, and the build matches that image byte for byte. The thresholds were tuned with it on one door and one person; check them on a walk of your own.
- The string's power, 0.5 W a pixel and 4.2 A for 100 pixels at full white (2.1 A at the 50 percent cap), is read from the string tags and was not metered. Read your own tags.
- 915 MHz is the Americas' band: use the radio board variant and the transmit level your region allows. The link has no encryption; the tag only stops other people from sending commands.
- The data resistor: the scene draws 330 ohm and the wiring file allows 220 to 470 ohm; the value in the box at the door is not recorded, and the first bench run on an LP-MSPM0G3507 had none.
- Only the `--radio-stacked` build of the box has run. The other two builds (radio on jumpers, and with the Audio BoosterPack) were built and not flashed.

### Numbers and sources

| | Value | Source |
|---|---|---|
| Flash and RAM of the box image (build of 2026-12-04, not the one at the door) | 956,768 of 1 MB flash, 23,437 of 256 kB RAM (100 pixels, 25 looks; the five recordings of the [Jack-o'-Lantern Jukebox](../../site/project-jack-o-lantern-jukebox.html), 849.6 kB together, are linked in and take most of the flash) | `portability/holiday-lights/boards/mspm33c321a/README.md` |
| Pixel stream | SPI at 80 MHz / ((1 + 14) x 2) = 2.667 MHz, clock phase 1, 3 SPI bits per pixel bit, 902 bytes and 2.7 ms for 100 pixels | `portability/holiday-lights/boards/mspm33c321a/README.md` |
| Signal at the gateway, box at the door at -5 dBm | -86 to -90 dBm, first hour; on the bench -63 to -65 dBm | `portability/holiday-lights/measurements/door-box-2026-11-29.md` |
| Commands confirmed, one a second | 19 of 21 at the gateway's -5 dBm, 20 of 20 at 10 dBm, each signed again up to 3 times when not confirmed | `portability/holiday-lights/measurements/door-box-2026-11-29.md` |
| Radio | 915 MHz, 2-GFSK, 50 kbps, 25 kHz deviation, sync word 0x930B51DE, one fixed channel | `portability/holiday-lights/link/PROTOCOL.md` |
| Software | MSPM33 SDK 1.04.00.00, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, CCStudio 21.0.1 for the writer, Apple silicon Mac, macOS 26.5.1 | `portability/holiday-lights/boards/mspm33c321a/README.md` |
