# How do I get a TI LP-EM-CC2340R5 into Home Assistant over Zigbee?

Terms: ZHA, ZBT-2, coordinator, router, end device, NVS, LQI, RSSI, tilogger, SysConfig, UniFlash, OTA and ZBOSS are defined in [docs/vocab.md](../../docs/vocab.md). SysConfig is TI's settings tool: it turns the example's `.syscfg` file into C headers. UniFlash's `dslite.sh` writes the program to the board through the probe, the LP-XDS110ET debug probe that plugs into the board's USB. Errors and fixes: [FAQ.md](../FAQ.md).

It joined once. On 2026-10-05, TI's `onoff_light` example from the SimpleLink Low Power F3 SDK 9.21.00.36, with two lines changed in its `.syscfg` file, joined Home Assistant's Zigbee integration (ZHA) 37 seconds after the flash finished, and 20 of 20 on/off commands landed. A rerun of the same image on 2026-10-16 did not join, and the cause is not found ([why it did not join](#why-the-router-did-not-join-on-2026-10-16)), so treat this as a recipe seen to work once.

The two lines make the board a router and let it search all 16 channels; they are in [the next section](#the-fix-two-lines-in-the-syscfg). Latency, measured once each: median 95 ms at the first pairing, and about 5 s after a re-pairing about two hours later (cause **Unknown (suspected: Radio environment)**; [what was measured](#what-was-measured-and-what-was-not)).

Contents: [the two-line fix](#the-fix-two-lines-in-the-syscfg), [build and flash](#build-and-flash), [times](#times), [gotchas](#gotchas), [what was measured](#what-was-measured-and-what-was-not), [keep it running](#keep-it-running-automation-restart-update-recovery), [the 2026-10-16 rerun](#why-the-router-did-not-join-on-2026-10-16), [putting back a saved copy](#putting-back-a-saved-copy-of-the-flash-2026-10-16-passed), [what to do next](#what-to-do-next), [also tried: Bluetooth](#also-tried-bluetooth), [files](#files).

## The fix: two lines in the `.syscfg`

TI's example searches channel 11 only and starts its own network as a coordinator. **TI example default.** A home network is usually on another channel (this one is on 20), so the board never finds it, and nothing says so: the device is simply absent. In `onoff_light/on_off_light.syscfg`, set:

```text
zigbee.deviceType                    = ["zr"];
```

```text
zigbee.primaryChannels               = [11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26];
```

The first line makes the board a router (it was `["zc"]`, a coordinator that forms its own network). The second searches all 16 channels (it was unset, which means channel 11 only: `DEFAULT_CHANLIST` is `0x00000800`). You can also list just your network's channel. The generated `ti_zigbee_config.h` shows the channel mask. Everything else is TI's example as shipped.

Setup on the other end: a Nabu Casa Home Assistant Connect ZBT-2 (a USB Zigbee and Thread radio) plugged into a Mac mini on the home network, running Home Assistant in Docker with ZHA. The build, the flash and the command timings ran on an Intel MacBook, macOS 15.7.9, with TI Arm Clang 5.1.1, SysConfig 1.26.3 and UniFlash 9.6.0.

The board carries the CC2340R52 chip, 36 kB of RAM; the CC2340R53 is a 64 kB version on a separate board, LP-EM-CC2340R53. 1 kB = 1,024 bytes.

## Build and flash

Run these from the board folder, `cc2340r5/`, where the connection file is.

```bash
cd zigbee/onoff_light/freertos/ticlang
```

```bash
make -j4 SIMPLELINK_LOWPOWER_F3_SDK_INSTALL_DIR=/Applications/ti/simplelink_lowpower_f3_sdk_9_21_00_36_LTS \
         SYSCONFIG_TOOL=/Applications/ti/sysconfig_1.26.3/sysconfig_cli.sh \
         TICLANG_ARMCOMPILER=/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS
```

```bash
cd ../../../..
```

```bash
/Applications/ti/uniflash_9.6.0/dslite.sh --mode flash -c CC2340R5.ccxml -e -f -u zigbee/onoff_light/freertos/ticlang/onoff_light.hex
```

`-e` is `--verbose` (progress messages), not erase. The paths are where TI's installers put the tools on a Mac (`ccs2101` is CCStudio 21.0.1, which carries the compiler); change them if yours differ. The SDK, SysConfig and UniFlash downloads are listed in [What you need before you start](../README.md#what-you-need-before-you-start). `CC2340R5.ccxml` is the connection file committed in `cc2340r5/`; put your probe's serial number in it first (`xdsdfu -e` lists them), as in [the blink guide](../README.md#ten-minute-path).

Open the Zigbee network for joining before you flash. In Home Assistant: Settings, Devices and services, Zigbee Home Automation, Add device; joining stays open while that page shows "Searching for Zigbee devices". Or call the service from Developer tools, Actions: `action: zha.permit` with `data: {duration: 180}`. The device joins on its own: 37 seconds from the flash finishing on the first try, 58 seconds after it was removed and joined fresh, and about 5 seconds on a rejoin (not saved).

## Times

Every step ran from the terminal; the only hands-on check was looking at the LED.

| Step | Where | Waiting | Notes |
|---|---|--:|---|
| Copy the example, read its README, find the role setting | terminal | about 3 min | The example is a coordinator by default. Changed to router in the `.syscfg`. |
| Build (SysConfig plus TI Arm Clang, `make -j4`) | terminal | 30 s | |
| Flash | terminal | 14 s | UniFlash command line, same connection file as the blink run. |
| First join attempt | radio | about 6 min | Device never appeared. The 6 minutes went to finding out why: the channel-11 default above. |
| Rebuild with all channels, flash | terminal | 31 s build, 15 s flash | 275.7 kB of flash and 35.2 kB of the 36 kB of RAM, logging on, from the linker map of the same source rebuilt later that evening. UniFlash reports 281,418 bytes (274.8 kB) loaded from the `.hex`, which leaves out what the map counts but the hex does not carry. |
| Join | radio | 37 s | From the flash finishing to the device listed in ZHA. |
| 20 toggles from Home Assistant | network | 24 s | All 20 landed. Median 95 ms, min 73, max 292. |

The waiting times in the table add up to about 11.5 minutes, from the first command to the LED switching from Home Assistant. Without the 6-minute channel detour, about 5.5.

## Gotchas

1. **TI's Zigbee examples listen on channel 11 only.** **TI example default.** The fix is the `primaryChannels` line above. Prove the join from Home Assistant's device list, not from the board's log.
2. **The serial log is binary, and TI's decoder `tilogger` fails on a Mac as shipped (`unpack requires a buffer of 8 bytes`).** **Tool or docs.** The one-line fix to the decoder is in [FAQ.md](../FAQ.md).
3. **The device shows up as "unk_manufacturer unk_model".** **TI example default.** The example does not fill the Basic cluster's manufacturer and model strings (the Zigbee attributes that name a device). Home Assistant lists it under those names and exposes it as a switch, not a light. Harmless, but a newcomer will wonder if it is theirs. The IEEE address starts with `00:12:4b`, TI's prefix.
4. **To start over, remove the device in Home Assistant first, and wait.** **Our mistake.** We re-paired too fast. The example keeps its Zigbee network settings in the chip's non-volatile storage (NVS, the `NVRAM` region in its linker map). Remove the device in Home Assistant, wait until it is gone from the device list, then reflash or use the example's reset button. Re-pairing before Home Assistant had finished removing the device left a stale record and `Failed to send request: device did not respond`. Why the device did not answer at all is **Unknown (suspected: the chip erase resets the board's network security counters while the coordinator remembers the old ones)**. UniFlash's settings file for this chip family sets a chip erase during every program load by default, and this repo's connection file does not change it; whether a reflash alone made the board forget its network was not checked.
5. **RAM is nearly full.** **TI example default.** The example ships with logging on, which leaves 799 bytes of the 36 kB free. The same router with logging off leaves 5.9 kB (linked only, not flashed, 2026-10-13). Turn `loggingEnabled` off in SysConfig before adding anything.
6. **Stale bytes on the serial port.** **Unknown.** After a flash, the first read of the serial port showed lines from the previous program. The cause was not checked. Flush the port first (`termios.tcflush`) or read twice, and wait for the new program's own output. This is also in [FAQ.md](../FAQ.md).

## What was measured, and what was not

All of this is the LP-EM-CC2340R5 as a Zigbee router in Home Assistant ZHA, with a ZBT-2 coordinator, on 2026-10-05.

- Measured once: join time; 20 switch commands with success count and latency from this Mac; link quality as reported by the coordinator at the first pairing, LQI 60 and RSSI -85 dBm. (LQI is the coordinator's 0 to 255 link-quality score, higher is better. RSSI is received signal strength in dBm, closer to 0 is stronger; -85 dBm is weak.) The distance between the desk and the coordinator was not measured.
- The latency includes the network hop between the Mac and the Home Assistant host (13 to 43 ms for a plain API call), ZHA, the coordinator, the air, the board, and the response back. The Home Assistant call returns after the board acknowledges the command, so the air round trip is inside the call time.
- Re-measured about two hours later: after other images were flashed and the board was removed and re-paired, 30 of 30 commands landed with a median of about 5 s (3.5 to 7.0 s). Link quality after the re-pairing: the coordinator's readings of this board that evening, none during a transfer: LQI 36 to 48, RSSI -88 to -91 dBm (observed 2026-10-05; not saved). None was taken during the over-the-air update tests. **Unknown (suspected: Radio environment).** The route through other Zigbee devices was not checked. Measure more than once before quoting a latency.
- End device, measured once: TI's on/off switch example, built as an end device, rejoined the network 15 s after flashing. Its device type and sleep behavior were not confirmed; TI's OTA client example, also an end device, joined and was listed as an end device ([../matrix/README.md](../matrix/README.md)).
- Not measured: current, range, packet loss over hours, behavior as a sleepy end device, and anything about Thread. The board was a router here because routers stay awake and are the simplest thing to command.

## Keep it running: automation, restart, update, recovery

What this board controls is its own red LED, through a switch entity in Home Assistant. It is not a mains light fitting. Each line says whether it has been run.

| Part of the job | How | Status |
|---|---|---|
| Parts | The LP-EM-CC2340R5 board, the LP-XDS110ET probe and a Home Assistant Connect ZBT-2 coordinator, plus a computer already running Home Assistant. The probe and the coordinator are reused on later builds | Not a run: parts checked on the sellers' pages |
| The entity | ZHA lists the board as `unk_manufacturer unk_model` with one switch entity (gotcha 3); its entity id is on its device page | Run 2026-10-05 |
| One automation | [home-assistant/automation-sunset.yaml](home-assistant/automation-sunset.yaml): the switch on at sunset and off at 23:00, as two automations. Paste them into `automations.yaml` with your entity id, or rebuild it in the automation editor | **Not run** |
| Restart: power loss | Unplug the probe's USB cable for 30 s, plug it back in, then switch the entity from Home Assistant. Expected: the board keeps its network settings in NVS (gotcha 4) and answers without being paired again. Pass: 20 of 20 commands land within 2 minutes of power returning | **Not run**: blocked by [the failed rerun](#why-the-router-did-not-join-on-2026-10-16) |
| Restart: Home Assistant | Restart Home Assistant, then switch the entity. Pass: 20 of 20 land | **Not run**: blocked by [the failed rerun](#why-the-router-did-not-join-on-2026-10-16) |
| Update | Over the air from Home Assistant: twelve transfers of TI's OTA client example, none finished; the best reached 88.74% with a mains-powered Zigbee plug beside the board, and from the desk alone the best was 7.20%, most stopping under 1%. Cause unknown ([experiment](../../docs/experiments/2026-10-05-cc2340r5-zigbee-ota-home-assistant.md)). The update that works is a reflash over the probe (Build and flash above). UniFlash's settings file for this chip family sets a chip erase on every load ([oad/README.md](../oad/README.md)), which should clear NVS too (not checked); whether a reflash alone made the board forget its network was not checked (gotcha 4). Plan to remove the device in Home Assistant and pair it again after a reflash | Reflash run; keeping the pairing across a reflash not run |
| Recovery | Back up the shipped flash before the first write and put it back with the commands in [AGENTS.md](../AGENTS.md) (Backup, Restore). For copies the browser bench saved: `cc2340r5/restore-from-page.sh <folder>` | The page-copy route passed on 2026-10-16 (see below) |

## Why the router did not join on 2026-10-16

**Unknown.** The CC2340R5 `onoff_light` router image from this page (`onoff_light.hex`, rebuilt byte for byte from the committed source) was flashed or reset three times with ZHA's joining open for about 4 minutes each, the device removed from ZHA first once; it never appeared in ZHA's device list. As a control, the same board with the Zigbee alarm image (`../zigbee-alarm/`, an end device) joined in 31 s and then 7 s on the same network, whose coordinator and three routers were up. The light's own log (tilogger, gotcha 2) is inconsistent between tries. In one, "Device (1) STARTED OK" (1 is a router) and "Successful steering" (steering is the stack's search for a network to join) 6.2 s after a reset. In another, with a debug copy that would print the network it joined, steering was cancelled at 6.3 s (ZBOSS internal signal code 55) and the stack reported no active links left at 16 s (signal code 24), with no join to print. Home Assistant's network is on channel 20, PAN ID (network number) 0xDE8D. Cause not found; which network, if any, the light joins is not established. Until it is found, the automation and restart checks above cannot run. Next: find what cancels steering (the example's start-up and button handling), and repeat with the coordinator's own log open.

## Putting back a saved copy of the flash, 2026-10-16: passed

This is the recovery route from the Keep it running table, tried on the same board with the Zigbee alarm image. With the alarm image joined, the bench page wrote its Bluetooth light and saved the alarm image as two `.bin` files first. `cc2340r5/restore-from-page.sh` put them back in 30 s. Main flash and the CCFG (the chip's boot settings) read back identical, except 375 bytes inside the NVS area (0x7F000 to 0x7FFFF) that the alarm wrote as it started. Home Assistant then read the device's IAS Zone state (the alarm sensor's on or off state) over the air, with the same network address and no re-pairing. The board was then returned to the Bluetooth light it held before, read back identical.

## What to do next

- Keep logging off if you add application code (gotcha 5).
- To test Bluetooth, Thread, or an over-the-air update on the same board, see [../matrix/README.md](../matrix/README.md).

## Also tried: Bluetooth

TI's Bluetooth examples on this board, with flash-to-air, connection and echo times from a Mac: [../matrix/README.md](../matrix/README.md) and the CSV rows in `data/results/cc2340r5.csv`.

## Files

- `onoff_light/`: TI's example with the two-line change. `build.txt` and `build2.txt` are the two build logs; build outputs are not committed.
- `home-assistant/keep_running.py`: the restart and automation checks from the Keep it running table, run against a real Home Assistant (not yet run, blocked by the failed rerun).
- `home-assistant/automation-sunset.yaml`: the sunset automation described above.
- `toggle-bench.txt`: the 20 toggles from Home Assistant, call time and state time for each.
- `log-decoded-sample.txt`: a stretch of the board's log after a join, decoded with tilogger.
- `serial-join.txt`: the raw serial capture of the join (binary; decode it with tilogger, gotcha 2).
- `flash.txt`, `flash2.txt`: UniFlash's output for the two flashes. They ran without verify (`-v`), so they say nothing about the mismatch at 0x4E020750 seen on other images.
- Every number is also a row in `data/results/cc2340r5.csv`.
