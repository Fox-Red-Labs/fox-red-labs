# AI assistant notes for the front-door light box (holiday-lights)

A coding assistant that has not seen this build trips on a few things that each cost an evening on the bench: an SPI setting that shows a still rainbow, a radio that pads its writes with the wrong byte, an interrupt that lands in the middle of a pixel frame, and a key that must never reach the repository. This file is the short list. Each line comes from a run, and the run is named.

Terms: [docs/vocab.md](../../docs/vocab.md). **SPI** is the serial bus the box uses to send pixel bits; **WS2811** is the 12 V pixel chip; **SipHash** is the keyed hash that signs each command; **nonce** is the random number the box draws at each power-on. 1 kB = 1,024 bytes.

**How to use it.** Copy this file into the top folder of your own project as `AGENTS.md`. Paths below are from the repository root.

## What the build is

| Part | Fact |
|---|---|
| Box | LP-MSPM33C321A with the BP-CC1407P-9-FE plugged onto header 2 (J5 to J8), 100 pixels on J2 pin 15 (PB8). Build with `portability/holiday-lights/boards/mspm33c321a/build.sh --radio-stacked` (`portability/holiday-lights/boards/mspm33c321a/README.md`) |
| Link | 915 MHz, 2-GFSK, 50 kbps; commands carry a 4-byte SipHash tag, the box's nonce and a rising counter (`portability/holiday-lights/link/PROTOCOL.md`) |
| Gateway | LP-CC1354P10-1 running `portability/holiday-lights/gateway/lights_gateway.c`, TI's `rfPacketRx` example with one file replaced; it passes packets and holds no key (`portability/holiday-lights/gateway/README.md`) |
| Hub | `portability/holiday-lights/hub/lights_hub.py`, Python 3.12 or newer, standard library only; 42 tests (`portability/holiday-lights/hub/README.md`) |
| Radar | IWRL6432BOOST image; J2 pin 6 (DCA_LP_HOST_INTR_1) to the box's J2 pin 11 (PC16); it builds with `door.cfg`, and that build is byte for byte the image that ran at the door (checked 2026-12-21); `APPROACH_CFG=sdk` gives the SDK configuration, which failed as a door sensor on 2026-12-05 (`portability/holiday-lights/boards/iwrl6432boost/README.md`) |
| Measurements | `portability/holiday-lights/measurements/door-box-2026-11-29.md` |

## Do not

1. **Commit the link key.** The key is 16 random bytes in a file outside the repository; `build.sh` reads it from `HL_LINK_KEY_FILE` and the hub from `--key-file`. With no key file the build uses the public test key 00 01 .. 0f and says so at build time and at power-on (`portability/holiday-lights/boards/mspm33c321a/build.sh`).
2. **Send 12 V to a LaunchPad pin.** The string's +12 V goes to the string only; the supply's minus joins the board's ground at one point (`portability/holiday-lights/boards/mspm33c321a/PINS.md`).
3. **Run the radio with no antenna** (the BP-CC1407P-9-FE's SMA socket ships with no antenna; screw one on before power: `docs/builds/holiday-lights-box.md`, step 4).
4. **Flash this image with `frl flash`.** OpenOCD stalled mid-write on an earlier 951 kB build and wedged the board; the wait-for-debug script `mspm33c321a/tools/recover_restore.js` wrote it and read it back (`data/recovery.json`, `mspm33c321a/AGENTS.md`).
5. **Drive PA21 or BoosterPack pin 5 on this board.** It is the VREF- pin tied to ground (`portability/holiday-lights/boards/mspm33c321a/PINS.md`).

## Traps that cost a run

| Symptom | Cause | Fix | Seen |
|---|---|---|---|
| The string shows a still rainbow | SPI clock phase 0 leaves a 1.5-bit gap after every byte, and the pixels read the gap as data | `SPI1.phase = "1"` in the syscfg; bit rate 2.667 MHz | LP-MSPM0G3507, 2026-11-28 (`docs/experiments/2026-11-11-holiday-lights-engine-g3507.md`) |
| The radio will not finish setting up | The padded SPI write of the persist-config frame was filled with 0xFF, and the CC1407P counted the pad in and reported a CRC error | Pad with 0x00: `-DHB_PAD_BYTE=0x00` in `build.sh` | LP-MSPM33C321A, 2026-11-29 (`portability/holiday-lights/boards/mspm33c321a/README.md`) |
| The string flashes every 10 s | The 10 s status send's radio interrupt landed in the middle of a pixel frame, and the pixels took the pause as end of frame | Hold the radio interrupts until the frame is out | LP-MSPM33C321A, 2026-11-29 (same README) |
| Every status send fails with INVALID_STATE | The send stored a new receive command into a slot that was still running | Wait for the running receive window to end before the send | LP-MSPM33C321A, 2026-11-29 (same README) |
| A color from the phone shows nothing | A fixed color is drawn only by the steady looks | Switch to a steady look first (the hub does it) | door box, 2026-11-29 (`portability/holiday-lights/hub/README.md`) |
| Commands are lost at the door | The link is weak: -86 to -90 dBm at the gateway with the box at -5 dBm | Suspected cause: the weak link. The gateway at 10 dBm went with 0 of 20 lost against 2 of 21 (a small test, one door; 1 of 31 lost at -5 dBm with a change every 2 s) | door box, 2026-11-29 (`portability/holiday-lights/measurements/door-box-2026-11-29.md`) |
| A walk-up shows nothing | The everyday look is the same as the walk-up look (candy cane) | Use a different everyday look | door box, 2026-11-30 (`portability/holiday-lights/boards/mspm33c321a/README.md`) |
| The radar stops triggering | No cause recorded; twice early on, reliable in daily use since its door image was written back on 2026-12-05, not yet in a logged run longer than that day's 9.5-minute bench check (8 trips) (during the first, its output pin was wired to ground by mistake, so that stall may be that wire; the second had no such wire) | Replug the radar's USB; log its console for an hour before trusting it | door box, 2026-11-30 (`portability/holiday-lights/measurements/door-box-2026-11-29.md`) |

## Checks to run before and after a change

| What | Command | Expect |
|---|---|---|
| Engine and WLED layer | `bash portability/holiday-lights/host/run.sh` | `2280376 checks, 0 failed` and `49 checks, 0 failed` |
| Packet code | `bash portability/holiday-lights/link/host/run.sh` | `93 checks, 0 failed` |
| Box logic | `bash portability/holiday-lights/boards/mspm33c321a/host/run.sh` | `52 checks, 0 failed` |
| Radar logic | `bash portability/holiday-lights/boards/iwrl6432boost/host/run.sh` | `195 checks, 0 failed` |
| Hub | `python3 portability/holiday-lights/hub/test_hub.py` | `Ran 42 tests`, `OK` |

Run on 2026-12-04, all passing.
