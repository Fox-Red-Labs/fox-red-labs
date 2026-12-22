# Front-door light box: problems and fixes

Checked 2026-11-28 to 2026-12-05 on one LP-MSPM33C321A box at one front door, one LP-CC1354P10-1 gateway and one IWRL6432BOOST radar. Terms: [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes. Build steps: [README.md](README.md). Assistant notes: [AGENTS.md](AGENTS.md).

### The string shows a still rainbow, or the wrong colors

If one color is wrong (red where green should be), the string's color order differs: change `order` (`rgb` is the default) in the light engine's setup. String chips differ in byte order. If the whole string shows a still rainbow, set the SPI clock phase to 1 (`SPI1.phase = "1"` in the syscfg) and the bit rate to 2.667 MHz. With phase 0 the SPI leaves a 1.5-bit gap after every byte, and the WS2811 pixels read the gap as data. Seen on the LP-MSPM0G3507 on 2026-11-28; `docs/experiments/2026-11-11-holiday-lights-engine-g3507.md`.

### The radio will not finish setting up, and reports a CRC error

Pad the persist-config write with 0x00: `-DHB_PAD_BYTE=0x00` in `boards/mspm33c321a/build.sh`. The padded SPI write was filled with 0xFF and the CC1407P counted the pad in. `boards/mspm33c321a/README.md`.

### The string flashes every 10 seconds

Hold the radio interrupts until the pixel frame is out. The 10 s status send's radio interrupt landed in the middle of a frame, and the pixels took the pause as the end of the frame. `boards/mspm33c321a/README.md`.

### Every status send fails with `INVALID_STATE`

Wait for the running receive window to end before the send. The send stored a new receive command into a slot that was still running. `boards/mspm33c321a/README.md`.

### A color picked on the phone shows nothing

Switch to a steady look first; the hub does this by sending `color off` and then `mode <name>`. A fixed color is drawn only by the steady looks. `hub/README.md`.

### Commands are lost at the door

The gateway program ships at 10 dBm (`GW_TX_DBM` in `gateway/lights_gateway.c`), and the box sends at 10 dBm in the 2026-11-30 image; check your region's power limit before going higher. Suspected: the radio environment. At the door the gateway heard the box at -86 to -90 dBm with the box at -5 dBm; 2 of 21 commands were lost at -5 dBm and 0 of 20 at 10 dBm, one change a second, one door (a small test; 1 of 31 were lost at -5 dBm with a change every 2 s). The signal was not re-read after the box was also raised to 10 dBm. `measurements/door-box-2026-11-29.md`.

### The hub logs `node restarted (new nonce)` again and again

Power the box from the other source (the 12 V to 5 V USB converter in the box, or a USB power bank), write down which one, check each plug and joint on that path, and search the hub's log for `node restarted`. Suspected: the box's power, not tested. The box picks a new nonce (a random number it reports to the hub) only at power-on and its image has no watchdog or self-reset, so each line is a power loss or a reset at the board. On the porch on 2026-12-05 the hub logged 15 of these lines from 14:34 to 14:56, with two `off` commands lost (`lost (no confirmation after 3 tries)`), then none for 5 h 17 min to the log's last line; what changed at 14:56 is not known, and whether the board ran on the converter or a USB power bank was not recorded. `measurements/door-radar-2026-12-05.md`.

### A walk-up shows nothing

Use an everyday look that differs from the walk-up look. The everyday look was the same candy cane as the greeting, so nothing changed. `boards/mspm33c321a/README.md`.

### The radar's console prints `Warning: Frame Time is not enough to transfer all the configured TLVs!!!`, and walk-ups do not trip it

Build the radar image with a configuration of your own (`APPROACH_CFG=<file>`) and tune it on your own walk. On the bench on 2026-12-05 the default build, with the SDK's own radar configuration, printed this warning about 10 times a second (6,014 lines in 10 minutes) at 115200 baud. It raised its output 3 times, each with a printed range of 0.0 m, and a person seated about 1 m in front did not trip it. The SDK's file sets 1,250,000 baud and the build leaves that line out, so the frame's output may not fit at 115200 (suspected, not tested). The image that ran at the door uses another configuration and tripped on 8 of 8 walks at 1.0 to 3.4 m. `measurements/door-radar-2026-12-05.md`.

### The radar stops triggering

Replug the radar's USB (or run `xds110reset`), and log its console for an hour before trusting it. It happened twice early on; after its door image was written back on 2026-12-05 it has triggered reliably in daily use (the builder's report; the only logged run since is that day's 9.5-minute bench check, 8 trips). During the first, the radar's output pin had been wired to ground by mistake, which may be why (suspected, not tested); the second had no such wire and no cause was recorded; a box restart was not ruled out (the entry above; search the hub's log for `node restarted` at that time). No hour-long console log was taken. `measurements/door-box-2026-11-29.md`, `measurements/door-radar-2026-12-05.md`.

### `frl flash` stalls on the box image and the board stops answering

Write the image with the wait-for-debug script `mspm33c321a/tools/recover_restore.js`, not OpenOCD, then check it with `frl verify-image`. Suspected: OpenOCD on an image this size, not the chip. OpenOCD stalled once, mid-write, on an earlier 951 kB build and wedged the board; the script wrote the same image and read it back. Only one image and one probe were tried. `data/recovery.json`.

### `Not installed: f2_sdk` when the gateway build starts

Install TI's SimpleLink CC13xx CC26xx SDK 8.33.00.16 in its default folder, or set `FRL_F2_SDK=<the SDK folder>`. The gateway is TI's `rfPacketRx` example with one file replaced, so the build needs the SDK and its built libraries. `gateway/README.md`.

### The gateway's serial port is silent after DSLite wrote it

Run `xds110reset -s <probe serial>`. A DSLite write does not start the program on the LP-CC1354P10-1; after the reset the banner `lights gateway: CC1354P10 listening at 915 MHz` prints within a second. Seen 2026-12-04. `gateway/README.md`.

### `radar config not found: ... Set APPROACH_CFG=<a radar CLI config file>`

Check that `MMWAVE_L_SDK` names MMWAVE-L-SDK 05.05.04.02, or that the file in `APPROACH_CFG` exists. Without `APPROACH_CFG` the build takes the SDK's own `TrackingClassification_HighBw_4Ant.cfg`. `boards/iwrl6432boost/README.md`.

### The hub shows "last command result" 3

A packet with a wrong tag reached the box. It does not by itself mean your key is wrong, because anyone with a radio can send one; if every command shows 3, check that the hub and the box were built with the same key file. `link/PROTOCOL.md`.

### `cc: command not found` when a script starts

Install the Xcode command line tools: `xcode-select --install`. The host tests and the build scripts call the system C compiler. `docs/builds/holiday-lights-box.md`.

### `build.sh` stops with exit code 2

Usually the script did not find the MSPM33 SDK or TI Arm Clang in the default `/Applications/ti` folders; it also exits 2 for a bad flag or a `--pixels` value out of range. Install them there or point the script at them as its header comment says. `boards/mspm33c321a/build.sh`.

### The console prints `WARNING: TEST LINK KEY 00..0f in this image. Anyone can command the box.`

Build again with `HL_LINK_KEY_FILE=<your key file>`. With no key file the build uses the public test key, which every copy of this repository knows. `boards/mspm33c321a/main_lightbox.c`.

### `no running Docker: the .out is built, the appimage is not`

Start Docker and run `boards/iwrl6432boost/build.sh` again. The radar's boot image is made with TI's image tools in two Docker containers; without Docker the script stops after the `.out`. `boards/iwrl6432boost/README.md`.

### `ModuleNotFoundError: No module named 'serial'` when the hub starts with `--port`

Run `python3 -m pip install pyserial`. The hub imports pyserial only for a real serial port; the simulator and the tests do not need it. `hub/README.md`.
