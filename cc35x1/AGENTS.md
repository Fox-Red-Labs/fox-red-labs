# What should an AI coding assistant know before working on a TI LP-EM-CC35X1 LaunchPad development kit?

That the chip must be activated once, by burning a key into fuses, before it accepts any program, and that the board has no debugger, so it needs a separate XDS110 plus its own USB-C cable. This file is the short list of what was learned, each item from runs on one board unless it says otherwise.

Terms: [docs/vocab.md](../docs/vocab.md) and the [LP-EM-CC35X1 FAQ](FAQ.md) in the Fox Red Labs repo. In short: **activation** is the one-time step that burns a security key into the chip's fuses; the **Toolbox** is TI's SimpleLink Wi-Fi Toolbox, the command-line tool that activates, signs and programs; **CoreMark** is a standard CPU speed test; **OTA** is an over-the-air update; **CSI** is Wi-Fi channel state information. 1 kB = 1,024 bytes; 1 MB = 1,024 kB. Checked 2026-10-08 to 2026-10-11 on an Intel Mac, macOS 15.7.9, with SimpleLink Wi-Fi SDK 10.20.00.39, Wi-Fi Toolbox 4.3.23, SysConfig 1.28.0 and TI Arm Clang 5.1.1.LTS, on one LP-EM-CC35X1 Rev A with the CC3551E chip and debugger firmware 3.0.0.22.

**How to use it.** Copy this file into the top folder of your own project as `AGENTS.md`. Most coding assistants read that name; for one that reads `CLAUDE.md`, copy it under that name or add the line `@AGENTS.md` to your `CLAUDE.md`. Paths below in backticks starting `cc35x1/` are in the Fox Red Labs repo, where the evidence for each line lives; they are not in your copy, and links in this file only work inside that repo.

## The board

| Part | Fact |
|---|---|
| Chip | CC3551E: Arm Cortex-M33 at 160 MHz, 1.1 MB RAM, Wi-Fi 6 on 2.4 and 5 GHz, Bluetooth LE 5.4 (TI data sheet SWRS337B, per `cc35x1/README.md`) |
| Flash | 8 MB external flash chip (IS25WJ064F, found by `detect_flash_type`) (`cc35x1/README.md`) |
| On the board | RGB LED, two buttons, temperature sensor, accelerometer, chip antenna, 40 header pins (`cc35x1/README.md`) |
| Debug probe | None on the board. Plug it onto an LP-XDS110ET or LP-XDS110 with the TGT VDD jumper on EXT, and plug a second USB-C cable into the board for power. Leave J4 and J6 on the lower two pins (`cc35x1/README.md`) |
| Serial | `/dev/cu.usbmodem<probe serial>1`; the port ending in 4 stays silent (`cc35x1/FAQ.md`) |
| Cycle counter | `DWT->CYCCNT` reads 0 in programs loaded this way; time with the FreeRTOS tick, 1 ms (`cc35x1/FAQ.md`) |
| Zephyr | Zephyr 4.4.2 has no CC35xx board (`cc35x1/RESULTS-cc35x1.md`) |

## Start here

Tools it was built with: SimpleLink Wi-Fi SDK 10.20.00.39 (`<SDK>`), SimpleLink Wi-Fi Toolbox 4.3.23 (`<Toolbox>`), SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS (TI tested the SDK with 4.0.4.LTS).

Probe: an LP-XDS110ET or LP-XDS110 under the board, TGT VDD jumper on EXT, J4 and J6 on the lower two pins, and a second USB-C cable into the board for power. The probe serial is the eight characters `xdsdfu -e` prints.

Activation comes first and cannot be undone. Check it (read-only), from `<Toolbox>`; only if it says `Life cycle OPERATIONAL is not valid`, and only when the person agrees, run the `custom_activation` command in `cc35x1/README.md` step 3 (about 5 s):

```bash
./simplelink-wifi-toolbox programmer -i XDS110 -param1 <probe serial> get_fuse_data --flash_type IS25WJ064F --activation_type sdk_example_key --verbose
```

Backup: none is possible. The program sits in external QSPI flash behind the chip's security and the Toolbox has no read-back command. Save the output of the command above instead.

Build, in the example's `freertos/ticlang` folder (copy `<SDK>/examples/rtos/LP_EM_CC35X1/drivers/empty` first). Four paths, because the SDK's `imports.mak` names folders a Mac lacks; `GCC_ARMCOMPILER=` stays empty:

```bash
make SIMPLELINK_WIFI_SDK_INSTALL_DIR=<SDK> SIMPLELINK_WIFI_TOOLBOX_INSTALL_DIR=<Toolbox> SYSCONFIG_TOOL=/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh TICLANG_ARMCOMPILER=/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS GCC_ARMCOMPILER=
```

Sign the images with the Toolbox image builder (`<build>` is the absolute path of the build folder; `cc35x1/prebuild.sh` has the same lines):

```bash
make -s -f <Toolbox>/scripts/makefile all SDK_DIR=<SDK> SYSCONFIG_ARTIFACT=<build> BUILD_DIR=<build> BUILD_ARTIFACT=<build>/empty.out TOOLBOX_DIR=<Toolbox>
```

Flash, with absolute paths inside `tool_settings.json`. The Toolbox does not reset the board afterwards; press S1 or run `xds110reset -s <probe serial>`. Do not flash a raw `.bin` from address 0.

```bash
./simplelink-wifi-toolbox programmer -i XDS110 -param1 <probe serial> programming --tool_settings <absolute path to tool_settings.json>
```

Check: the red LED toggles once a second (60 s from an edited line to a blinking LED, 20 s for a program-only change). The period is set in the example's source (README step 4). Serial is `/dev/cu.usbmodem<probe serial>1` at 115200 for TI's examples.

Restore: reprogram TI's prebuilt Network Terminal, `programmer/binaries/pre_complied_application/vendor_app_no_ota/vendor_app.CC35XXE.out` in the Toolbox folder. It is not a byte-exact image of what shipped, and the exact command was not recorded. After the Wi-Fi CSI program, erase everything before programming anything else:

```bash
./simplelink-wifi-toolbox programmer -i XDS110 -param1 <probe serial> full_flash_erase --flash_type AUTO_DETECT --activation_type sdk_example_key
```

## If you see this

| What you see | Cause | Do this | Check |
|---|---|---|---|
| `Process is stopped. Life cycle OPERATIONAL is not valid. Get fuse data failed` | The chip is not activated; the tool is fine | Ask before activating (above) | `get_fuse_data` prints the fuse table |
| `Path to programming_instructions after path correction couldn't be found` | Relative paths in `tool_settings.json` resolve under the Toolbox folder | Rebuild with an absolute build folder, or make the paths absolute | `programming` starts |
| Own FreeRTOS image programs fine and stays silent after a full erase | SDK `pthread_create` casts the stack byte count to `uint16_t`: `THREADSTACKSIZE` 65,536 gives a 0-word stack (`cc35x1/bench/speed/README.md`, 2026-11-13) | Keep `THREADSTACKSIZE` at 65,532 or less | The image prints its first line |
| Serial silent after programming over the Wi-Fi CSI program, even TI's own examples | The CSI program lays the flash out differently, and images programmed over it stay silent | Run `full_flash_erase` (about 16 s), then program as usual | The new image starts by itself and prints |
| Apple Home hangs on "Connecting" | The commissioning window closed; TI's Matter example keeps it open 300 s | Erase, program again, scan within 5 minutes | Device pairs |
| Matter log turns into 0x00 and 0x80 bytes once Bluetooth starts | Cause not found; pairing still worked | Read the start-up log in the first seconds | Start-up log readable |
| The CSI example never prints `DAP streaming ready` | Plugin 1.20's firmware prints `DAP inferencing ready` instead | Wait for `DAP inferencing ready`, then send `ED 08 00 9E` | A result every 2 s |
| OTA menu says `Invalid input` or `Invalid choice` | The example reads a line feed as an empty answer to the next prompt | Send only a carriage return after each answer | Menu advances |
| OTA `Show components in flash` lists slot 2 as `FAILED` | A board programmed through the Toolbox starts with its second slots in `FAILED` | Menu `3`, then the slot number (5 for the vendor image; about 20 s) | State becomes `READY` |
| Wi-Fi slows down while a CSI (presence) program runs, fine when the board is unplugged | CSI solicitation asks the access point for a frame every `csiSolPeriod` ms; `csiSolPeriod` is a `uint8_t` (`source/ti/drivers/net/wifi/wifi_host_driver/inc_adapt/wlan_if.h:1648` in SDK 10.20.00.39), TI's example here uses 7 ms (`cc35x1/matter/thermostat/csi/csi_glue.c:24`), a 20 ms build is 50 frames a second. Seen on one home network, three times on 2026-12-08; cause attribution from the code, not a packet capture | Turn solicitation off, or use a period of 100 to 255 ms, or enable it in bursts for an average of 1 a second or less; print the rate at start-up; test on a guest network | The network is as fast with the board on as off (`cc35x1/FAQ.md`) |
| You want to run a Wi-Fi build on a guest or isolated network, or the image must not reach the main network | A build that takes its network from a name and key in the source or a home folder can join any network it finds | Source `cc35x1/netprofile.sh` in the build: a local untracked profile file, an allow list of names, no profile means no join (`cc35x1/FAQ.md`, 2026-12-08; build side checked, join not run on a board) | The console prints the allow-list policy at boot and the image joins no other name |
| `ERROR rxData_DataPacketDisptcher(): Received VLAN packet - drop it` | Seen with a router that sends VLAN-tagged packets | Ignore it | Join, ping and iperf work |
| `Timeout expired connecting to Network` with only `[WLAN EVENT] Unexpected event [0x19]` before it | The board never found the network name; on macOS 15 `ipconfig getsummary en0` prints `<redacted>` for the name (`ports/wifi-provisioning-ble/`, 2026-10-25) | Type the network name; never read it from `ipconfig` | `[WIFI] connected, addr=` |
| `REFUSE (c) linker map ... describes 6256 kB of flash; this chip has 2696 kB` from `tools/preflight_image.py` | The check holds the two-slot layout of the board's current image; a single-slot image (the Wi-Fi CSI lab image) is judged against it, although erase-then-program rewrites the layout | Do not flash on the refusal alone: keep the running image's saved signed bundle ready, run `full_flash_erase`, then program; the Doom and CSI single-slot images did this on this board (2026-10-20, 2026-10-09) | Banner of the new image, then the bundle restores the old one |
| `[PYI-36117:ERROR] Failed to execute script 'simplelink-wifi-toolbox'` while signing, or `make: *** Terminated: 15` while linking, in a batch of builds | The disk was down to a few hundred MB; the Toolbox and linker die without saying so (2026-10-24) | Free disk (delete each example's build folder after programming), then rerun that example | Signing ends with a `.sign.bin` and programming writes the report file |
| `error: unresolved symbols remain` naming `lwip_rand` in your own network code | The SDK's `lwip.a` has no `lwip_rand` symbol | Use your own counter or the PSA random source | The link finishes (`portability/net-blocks/`, build 2026-11-13) |
| `cannot find file .../psa_crypto.a` after adding a library line for mbedTLS | SysConfig's `ti_utils_build_linker.cmd.genlibs` already links `mbedtls.a`; a hand-written line names a wrong path | Delete the line | The link finishes (`portability/net-blocks/`, build 2026-11-13) |
| Zephyr image console stops after `received ROM init complete.....`, `main()` never runs | Suspected: the default device tree describes a smaller flash layout than the 8 MB layout the Toolbox image set writes; not isolated by a trace | Build with the board's `lp_em_cc35x1_8m.overlay` (`-DEXTRA_DTC_OVERLAY_FILE`) (`ports/ble-uart-cc35x1/logs/console-boot-radio-stall.txt`, `ports/ble-uart-cc35x1/build.sh`) | The console reaches `main()` |
| `osi_filesystem: NVS mount failed: -45` then `fs_nvs: NVS not initialized` at boot | Suspected: bytes an older image left in the radio driver's NVS partition; flash was not dumped | The port's `nvs_prepare` erases that 32 kB partition (the start of `flash2`) when the mount fails: check your flash overlay before you use it on another layout (`ports/ble-uart-cc35x1/logs/console-boot-nvs-error.txt`, `ports/ble-uart-cc35x1/app/src/main.c`) | The NVS error is gone on the next boot |
| UART console loses bytes while a Bluetooth central streams through the NUS echo | At 115200 baud the console carries about 11.5 kB/s; a 20 kB/s stream is partly dropped from the console, not from the echo | Expect about 57 percent of the bytes on the console in a fast run (`ports/ble-uart-cc35x1/logs/console-run1-nus-lines.txt`) | `echo_drop=0` in the console line |
| Bluetooth scan shows "TI CC3xxx" while the advertisement says `FRL NUS CC35X1` | macOS shows the name from its cache | Match on the advertised name or the service UUID (`ports/ble-uart-cc35x1/logs/run1.txt`, `ports/ble-uart-cc35x1/host/nus_test.py`) | The central finds the board |
| `Wlan_Stop(TRUE)` returns -1 and the next start fails | Bit 0 asks for recovery, which is refused | Call `Wlan_Stop(0)` | -1 in 3 of 3; 20 cycles with 0 passed in 3 runs (`docs/research/forum-queue/evidence/2026-12-31-cc35x1-reconnect/how.md`) |
| `Wlan_ProfileGet` succeeds for 11 indexes with nothing saved | Indexes 5 to 15 return 0 with name length 0 | Count only a name length above 0, indexes 0 to 4 | 3 of 3 runs (`docs/research/forum-queue/evidence/2026-12-31-cc35x1-reconnect/logs/run2.log`) |
| `Wlan_Connect` to an absent network: no failure event in 40 s | Only periodic scan events arrive | Time out, `Wlan_Disconnect`, wait, retry | 4 of 4 runs (`docs/research/forum-queue/evidence/2026-12-31-cc35x1-reconnect/how.md`) |
| The board stays offline after the access point goes away | A `Wlan_Connect` network is forgotten on disconnect (source read, not run) | Call `Wlan_Connect` again | `docs/research/forum-queue/evidence/2026-12-31-cc35x1-reconnect/how.md` |
| A TI Zephyr build stops at signing: `the following arguments are required: --device` (Toolbox 4.3.23) | The build files do not pass the option | On tag `v4.4.0-ti-01.01.00.02` of `TexasInstruments/zephyr`, run `sed -i.bak 's/flash-images-builder /flash-images-builder --device CC35XXE /' zephyr/soc/ti/simplelink/cc35xxe/toolbox.cmake` | The Wi-Fi shell and Bluetooth peripheral build and, with the 8 MB settings below, run on an LP-EM-CC35X1, `cc3501e` target (`docs/research/forum-queue/evidence/2026-12-31-cc35-zephyr-manifest/run/how.md`) |
| TI Zephyr image programs with no error but the old image keeps booting | The plain build selects the 4 MB flash profile `is25wj032f`; the board is laid out for 8 MB | Build with `-DCONFIG_CC35XXE_FLASH_PROFILE_IS25WJ064F=y` and add `lp_em_cc35x1_8m.overlay` to `-DEXTRA_DTC_OVERLAY_FILE` (changed together; full command in `cc35x1/FAQ.md`) | Old image in 3 of 3 resets per build before; Wi-Fi shell booted 3 of 3 and scans returned 15, 14, 16 results in about 3.8 s; Bluetooth advertised 3 of 3 (`docs/research/forum-queue/evidence/2026-12-31-cc35-zephyr-manifest/run/how.md`). Probe resets only, no join, no connection |
| `bt_settings: settings_subsys_init failed (err -45)` on the TI Zephyr Bluetooth sample | Most likely the 4 MB-profile images written over the `storage` and `wifi-nvs` region | Erase those two partitions (this removes what is saved there) | Failed 3 of 3 before, advertised 3 of 3 after (how in `cc35x1/FAQ.md`, `err -45` entry) |

| `get_fuse_data` or `programming` stops with `PyXds110CommandError ... return error code -615` on a board whose console is silent | Cause unknown; seen on an erased board 2026-12-13 and 2026-12-14; `xds110reset` does not change it | Unplug the board's own USB-C cable for 30 s and plug it in (hands), then `get_fuse_data` read-only first | The fuse table prints (`ports/mqtt-tls-cc35x1/logs/board-state-2026-12-14.txt`) |

Traps shared with other boards: TRAPS.md.

## Update over Wi-Fi from the Digital Lab (route B, 2026-10-22)

The page drives TI's `ota_example` menu over the probe's serial port (115200); the board downloads a signed image from an HTTPS server on your computer, its bootloader checks and swaps it, and you keep it or go back. The module is `site/flash/cc35-ota.js`, its data `site/flash/cc35-ota.json`, its test `tools/webflash/cc35-ota.test.mjs`; the Mac run that proved it is `cc35x1/ota/` (`build.sh` builds and signs the example at a version, `bridge.py` and `drive.mjs` run the same module through a serial-to-TCP bridge).

- The board must already run the OTA example on the two-slot flash layout, a one-time Toolbox step (the `programming` command above, with `cc35x1/ota/build.sh 0.0.1.0` output). The layout comes from the image's build: `external_memory_configurator.json` says `"ota": true` (two vendor slots of 2,688 kB) for `ota_example` and `uart2echo`, and `"ota": false` (one 6,248 kB slot) in the Doom builds. Read that file in the last programmed build folder; the board cannot be read back.
- Reprogramming with the Toolbox over the same layout rewrites the primary slots only: 45 s for the 1.29 MB image, no layout change, no activation or fuse command.
- Console banner of `build.sh` images: `CC35xx OTA Example Application FRL <version>`. The version for the update comes from `action_request_extra.txt` (`primary_vendor_image_version`), not from syscfg; the server lists a file as `[NEW]` only when its header version is higher than the active one.
- Serve with TI's `tools/ota_https_server/ota_server.py --dir <folder>`; the board's own address check passed against `https://<Mac Wi-Fi address>:8443` with TI's playground certificates. Name the file `vendor_image_<version>.bin` (the server classifies by name).
- Answers end with a carriage return only. After a prompt the board keeps printing status and `Received VLAN packet - drop it` lines, so a prompt is found anywhere in the text, not at its end.
- The board echoes what you type, the Wi-Fi password included. The module mutes the echo until the next line break and masks the password in every log.
- Measured 2026-10-22 (SDK 10.20.00.39, Mac as server on the same Wi-Fi): scan 1.9 s, join 2.2 to 2.7 s, server query 0.4 to 0.6 s, download 3.6 s (20.5 s when the spare slot was left `FAILED`, which the board erases first), install under 0.1 s, restart into the new image 3.1 s, keep or go back 3.1 s. Update to 0.0.2.0 then go back to 0.0.1.0, update and keep 0.0.2.0, then 0.0.3.0 into the other slot: four rounds, all as expected. After a keep the slots swap roles; after a go back the rejected slot shows `FAILED` with its old version.
- A server that cannot be reached prints `Server query failed (HTTPS: -11, HTTP status: 0)` and returns to the download menu; a boot that finds a downloaded image offers install, cancel or continue (`candidate` in the module).
- `get_fuse_data` was not run that day. The chip is activated: it programmed with `sdk_example_key` twice that day.

## Radios and stacks

| Stack | What ran | Source |
|---|---|---|
| Wi-Fi, TI Network Terminal | Scanned 18 access points; joined a WPA2 network on 5 GHz in 5.74 s to an IPv4 address (ten runs); TCP 12.1 and UDP 16.0 Mbit/s to a Mac, ping mean 17 ms | `cc35x1/README.md` |
| Bluetooth LE | Advertised at 100 ms; the Mac saw it at -34 dBm and connected in 0.52 s | `cc35x1/README.md`, `data/results/cc35x1.csv` |
| Bluetooth provisioning | A Python script on the Mac gave the Wi-Fi login over Bluetooth; join in 7.13 s | `data/results/cc35x1.csv` |
| Bluetooth provisioning with saved network and MQTT (chained demo) | Builds at 1,337 kB; boots with no network and advertises 0.90 s after the banner; a network it cannot find times out in 16.2 s and falls back to advertising (5 of 5, 2026-10-25). The Bluetooth write, join and MQTT publish have not run | `ports/wifi-provisioning-ble/README.md` |
| MQTT through a throwaway broker | 720 of 720 requests answered over an hour, median 167 ms | `cc35x1/README.md`, `data/results/cc35x1.csv`; repeat with `cc35x1/mqtt-test/README.md` |
| OTA over HTTPS | 2026-10-09: downloaded 27.7 kB in about a second, rebooted into the new image, an unaccepted reset rolled back. 2026-10-22: four rounds of a 1.29 MB image driven by `site/flash/cc35-ota.js`, update in 12 to 28 s | `cc35x1/RESULTS-cc35x1.md`, this file |
| Matter over Wi-Fi, TI lighting example | Built on a Mac in about 11 minutes in an Ubuntu 22.04 container; commissioned into Apple Home; toggles confirmed | `cc35x1/matter/README.md` |
| Matter thermostat (this repo's data model) | Paired into Apple Home; Google Home not done | `data/results/cc35x1.csv` |
| Wi-Fi CSI presence, TI model | Builds and runs, a result every 2 s; said "presence" in 135 of 136 windows in an empty room, so it does not detect out of the box | `cc35x1/README.md` |

## What ran here

| Project | Result | Source |
|---|---|---|
| CoreMark | 718.91 per second at -O3 (4.49 per MHz); 354.11 at -Oz; cause of the high figure unexplained | `cc35x1/RESULTS-cc35x1.md` |
| Dhrystone | 1.344 DMIPS/MHz at -O3 without inlining | `cc35x1/RESULTS-cc35x1.md` |
| Room-occupancy networks | 500, 2k, 8k and 30k parameters fit: 0.602, 1.538, 6.25 and 24.4 ms at -O3 | `cc35x1/RESULTS-cc35x1.md` |
| UART loop | 4 kB correct at every speed from 115200 to 5 Mbaud; no report from 6 Mbaud up, cause not diagnosed | `data/results/cc35x1.csv` |
| SDK examples | 31 of 32 build; 29 of 31 booted | `data/results/cc35x1.csv` |
| Nordic UART Service echo (Zephyr) | A Nordic UART Service echo runs on TI's Zephyr (tag `v4.4.0-ti-01.01.00.02`) at ATT MTU 247 and a 15 ms interval: 600 of 600 1 kB blocks matched by CRC32 from one Mac with `bleak`, 20-byte round trip 59.8 ms, 19.17 to 20.17 kB/s each way | `ports/ble-uart-cc35x1/logs/run1.txt`, `ports/ble-uart-cc35x1/logs/run3.txt`, `ports/ble-uart-cc35x1/RESULTS-ROWS.csv` |
| Bluetooth driver in a Zephyr image | The Bluetooth controller driver loads the radio firmware through the Wi-Fi driver, which adds to the image (718.3 kB `zephyr.bin`) and does not scan or join. The port's boot code erases a 32 kB flash partition (`wifi-nvs`) when the NVS store does not mount | `ports/ble-uart-cc35x1/logs/size.txt`, `ports/ble-uart-cc35x1/logs/config-proof.txt` |

<!-- ports:start (tools/render_ports.py) -->
## Ports that ran here

Code written for other chips and tools, brought to this board. The files to copy, the command and what you see for each are in `docs/ports.md`; the method and a prompt to port your own are there too. Works ran and did what it should; Runs in part names the part that ran.

| Port | Status | Result | Evidence |
|---|---|---|---|
| DNS ad blocker (sinkhole) on the LP-EM-CC35X1 | Works | The LP-EM-CC35X1 answers DNS on UDP port 53: names on a blocklist get 0.0.0.0 and the rest is forwarded to your gateway. | `docs/experiments/2026-10-20-cc35x1-dns-sinkhole.md` |
| Doom engine (doomgeneric and rp2040-doom's design) on the LP-EM-CC35X1 and the LP-MSPM33C321A | Works | The rp2040-doom design plays all three shareware demos on the LP-EM-CC35X1 and the LP-MSPM33C321A, with frame checksums equal to a Cortex-M33 emulator. | `docs/experiments/2026-10-20-doom-smallest-ti-chip.md` |
| ESPHome Wi-Fi device on the LP-EM-CC35X1 | Works | A Wi-Fi ESPHome device runs on the LP-EM-CC35X1 with ESPHome's native API: a client on the board got 20 of 20 switch commands confirmed. | `docs/experiments/2026-10-13-esphome-cc35xx-platform.md` |
| Matter thermostat over Wi-Fi on the LP-EM-CC35X1 | Works | A Matter thermostat and occupancy sensor runs on the LP-EM-CC35X1, pairs into Apple Home and takes setpoint changes from the phone. | `docs/experiments/2026-10-10-cc35x1-matter-thermostat.md` |
| Nordic UART Service (Bluetooth LE serial) on the LP-EM-CC35X1 | Works | A Nordic UART Service peripheral runs on the LP-EM-CC35X1 on TI's Zephyr: a Mac with bleak looped 200 random 1 kB blocks through it in each of 3 runs, every CRC32 matching (600 of 600), 20 bytes round trip in 59.8 ms (middle of the three run medians), 19.17 to 20.17 kB/s each way at ATT MTU 247 and a 15 ms interval, connect in 1.15 to 1.24 s; the image is 718.3 kB of flash. | `ports/ble-uart-cc35x1/README.md` |
| uLisp Lisp interpreter on the LP-MSPM0G5187, LP-MSPM0G3507, LP-MSPM0G3519, LP-EM-CC2340R5, LP-EM-CC2755P10, LP-EM-CC35X1, LP-MSPM33C321A, LP-AM243 and LAUNCHXL-F2800137 | Works | uLisp, an Arduino sketch, gives a Lisp prompt on the serial port of the LP-MSPM0G5187, LP-EM-CC2340R5 and LP-EM-CC2755P10: 19 of 19 REPL (type-and-run loop) checks pass on each. | `ports/ulisp/README.md` |
| Holiday light show engine and the front-door light box: one plain-C engine on the LP-MSPM0G3507, the LP-MSPM33C321A with a sub-1 GHz radio pack, and (built only) the LP-EM-CC35X1 | Runs in part | Twenty-five light modes and a schedule wrapper in plain C, a WS2812 and WS2811 driver on SPI, a signed sub-1 GHz command link and a Python hub for Home Assistant. It runs 100 pixels of a 12 V string on an LP-MSPM0G3507 and at a front door on an LP-MSPM33C321A; a WLED-compatible JSON API plus DDP builds for the LP-EM-CC35X1 and has not run. | `portability/holiday-lights/README.md` |
<!-- ports:end -->

## Where the evidence lives

Start at `cc35x1/README.md`, then `cc35x1/FAQ.md` for each problem with its exact error and fix, `cc35x1/RESULTS-cc35x1.md` for numbers and `cc35x1/matter/README.md` for Matter. Rows are in `data/results/cc35x1.csv`. If this file is wrong about your board, correct the FAQ first.

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-31. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- The board looks dead at 115200 baud while the CSI image prints at 921600 (`cc35x1/FAQ.md`)
- the probe leaves USB right after a restore of the saved bundle (full flash erase, programming, xds110reset): no XDS110 with its serial and no serial ports. Seen twice, 2026-12-05 and 2026-12-07; the second time the console showed the restored firmware booting before the port went (`docs/experiments/2026-11-13-cc35x1-network-enablers.md`, `cc35x1/FAQ.md`, 2026-12-07)
- the Toolbox fails at connect with error -615 on every command (get_fuse_data five times, programming once, once with reset held) on an erased board, while OpenOCD reads the SWD debug port (DPIDR 0x4ba02477) and finds three access ports and no memory port. Cause unknown (`cc35x1/build/zephyr-ti-fork/flash-2026-12-13/RESULT.md`, 2026-12-14)
- The LP-XDS110ET timed out on the DC-DC version command (0x22), which CCStudio's HDR path never sends, and stopped answering USB string requests; about 30 s later eight other probes on more than one hub left USB at the same moment (10:43:13). Whether the probe caused the hub drop is not known (`docs/experiments/2026-12-21-energytrace-native-usb.md`, 2026-12-21)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Read the serial port at the image's rate (921600 for the CSI program) | remote | proven | `cc35x1/FAQ.md`, date not recorded |
| Press S1 or xds110reset -s <serial> after a Toolbox flash (it does not reset the board) (xds110reset is remote; S1 is hands) | remote | proven | `cc35x1/AGENTS.md`, date not recorded |
| Restore a saved signed bundle: full_flash_erase, then programming with the bundle's tool_settings.json, then xds110reset (needed after any over-the-air update, which moves the running slot) (the Sparky 0.0.33.0 image was erased and reprogrammed twice from its backup bundle: banner 0.0.33.0, Wi-Fi joined, wake turn reached the voice server) | remote | proven | `ports/xiaozhi/target-cc35x1/README.md`, 2026-11-02 |
| uhubctl -l <hub> -p <port> -a cycle -d 30 on the board's own hub port (power off for 30 s), then get_fuse_data (read only) before any programming (cleared the -615 connect error with the probe still on USB: the fuse read connected first time and programming then ran. The 7 s cycle that failed on 2026-12-07 was for a probe that had left USB) | remote | proven | `cc35x1/build/zephyr-ti-fork/flash-2026-12-13/RESULT.md`, 2026-12-14 |
| The hubs were reconnected; all 16 probes came back and answered their serial strings, and the LP-XDS110ET then ran HDR setup, calibration and a 3 s stream (tools/energytrace/xds110_usb.py now skips 0x22 on HDR probes) | hands | proven | `docs/experiments/2026-12-21-energytrace-native-usb.md`, 2026-12-21 |

<details>
<summary>Also tried, did not work (1)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| uhubctl power cycle (7 s) of the hub ports that went empty (the probe did not come back; a replug by hand is asked for) | remote | failed | `docs/experiments/2026-11-13-cc35x1-network-enablers.md`, `cc35x1/FAQ.md`, 2026-12-07 |

</details>

<!-- recovery:end -->
