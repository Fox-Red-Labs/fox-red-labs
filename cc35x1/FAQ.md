# What goes wrong with the TI LP-EM-CC35X1 LaunchPad development kit on a Mac, and how do you fix it?

Problems with the LP-EM-CC35X1 (CC3551E chip: Arm Cortex-M33, 160 MHz, 1.1 MB RAM, external flash, Wi-Fi 6 and Bluetooth LE) from a Mac terminal. Checked on a real board 2026-10-08. 1 kB = 1,024 bytes. Terms: [docs/vocab.md](../docs/vocab.md).

**What caused it**, one tag per answer:

| Tag | Meaning |
|---|---|
| Our mistake | Something was done wrong in the run. Listed so you do not repeat it |
| Setup or handling | How the hardware was plugged in or set up |
| Tool or docs | A TI tool bug, a missing tool, or a missing or wrong instruction |
| Chip limit | The silicon cannot do it |
| Unknown | Not found |

## Building

### `make` on a CC35X1 example stops at once, or SysConfig cannot find the Toolbox. Which paths does it need?

Pass four paths on the `make` line: the SDK, the Toolbox, SysConfig 1.28 and the compiler. The SDK's `imports.mak` (Wi-Fi SDK 10.20.00.39, read 2026-10-07) names `/Applications/ti/simplelink_wifi_toolbox_4_3_18`, `/Applications/ti/ccs2100/ccs/utils/sysconfig_1.28.0/sysconfig_cli.sh` and `/Applications/ti/ccs2100/ccs/tools/compiler/ti-cgt-armllvm_4.0.4.LTS`; a Mac with CCStudio 21.0.1 and Toolbox 4.3.23 has none of those folders. Every example makefile loads the Toolbox as a second SysConfig product, so the Toolbox path is needed even for a plain driver example. The line that works here:

```bash
make SIMPLELINK_WIFI_SDK_INSTALL_DIR=/Applications/ti/simplelink_wifi_sdk_10_20_00_39 SIMPLELINK_WIFI_TOOLBOX_INSTALL_DIR=/Applications/ti/simplelink_wifi_toolbox_macos_4_3_23 SYSCONFIG_TOOL=/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh TICLANG_ARMCOMPILER=/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS GCC_ARMCOMPILER=
```

TI tested the SDK with TI Arm Clang 4.0.4 (release notes); 5.1.1 is what CCStudio 21.0.1 installs. If a build fails only on a compiler message, that difference is the first suspect. Source: `cc35x1/prebuild.sh`.

## Activation and programming

### `get_fuse_data` prints `Process is stopped. Life cycle OPERATIONAL is not valid. Get fuse data failed`. Is the tool broken?

No: the chip is not activated, and the command needs an activated chip, so activate it with the ten-minute path in the [README](README.md) and run the command again. The command needs an activated chip (life cycle DEPLOYED) to print its table, and the error is the only way it shows OPERATIONAL. The Toolbox 4.3.23 CLI guide (read 2026-10-07) says only that the command gets fuse data and lists no such precondition; its Radio Tool notes name the two states, "not activated yet... OPERATIONAL" and "already activated... DEPLOYED". The board used here arrived this way. The command wrote nothing. Afterwards the same command prints the whole fuse table.

### `programming` stops with `Path to programming_instructions after path correction couldn't be found`

Rebuild the images with an absolute build folder, or replace the relative paths in `tool_settings.json` with absolute ones. The Toolbox looks for relative paths under its own install folder. The image builder writes whatever build folder you give it.

## Serial output

### The board's serial port is silent, or prints one or two odd characters

Check which program is on the board first: TI's SDK examples print at 115200, and the Wi-Fi CSI presence program prints at **921600** (`BAUD` in `csi/csi_run.py`). Read at the wrong rate and the port looks silent or prints junk, so a board running the CSI image looks dead at 115200. Then open the port and set that baud in the same program that reads it, and read `/dev/cu.usbmodem<probe serial>1`. On macOS the baud rate is set by the program that opens the port, so `stty -f` in one command and `cat` in another reads at the wrong rate. The other port (`...4`) stays silent. After a reset the board prints its banner again; `xds110reset -s <probe serial>` resets it.

### A new image programmed after the Wi-Fi CSI presence program prints nothing, even TI's own examples

Erase the whole flash first, then program. The CSI program lays the flash out differently, and every image programmed over it stayed silent, TI's Matter light included. From the Toolbox folder:

```bash
./simplelink-wifi-toolbox programmer -i XDS110 -param1 <probe serial> full_flash_erase --flash_type AUTO_DETECT --activation_type sdk_example_key
```

It takes about 16 seconds. Then program as usual: after an erase the new image starts by itself when programming ends, with no replug.

### My own FreeRTOS image programs without error and prints nothing, even after a full erase. Is it the stack?

Check the thread stack size in `main_freertos.c` first. TI's `pthread_create` for FreeRTOS (`source/ti/posix/freertos/pthread.c`) casts the byte count to `uint16_t` before it divides by 4, so a `THREADSTACKSIZE` of 65,536 wraps to 0 words, the thread dies before its first print and nothing reaches the UART. Any value up to 65,532 works; for more, create the task with `xTaskCreate` and a word count instead. The post-quantum image sat silent for 900 s three times (2026-11-02 and 2026-11-04) for this reason and printed everything at 65,532 (2026-11-13).

### The Matter log prints fine at start-up, then turns into a stream of 0x00 and 0x80 bytes

Seen on the Matter thermostat image once Bluetooth starts; the same bytes come back at every host rate, so it is not the rate. Pairing and control from the phone still work. Read the start-up log in the first few seconds after programming, and judge the device by its Bluetooth advertising and the phone app after that. Cause not found.

### Apple Home finds the Matter device but hangs on "Connecting"

The commissioning window has closed: TI's Matter example keeps it open for 300 seconds after start-up. Erase and program again, then scan within 5 minutes. Pressing S1 or holding SW1 to reopen the window was not run on the thermostat image.

### How do I print my own message from this board with frl, and put the old program back?

Run `FRL_RESTORE_IMAGE=<toolbox/tool_settings.json of the image you want back> frl run --board cc35x1 --recipe print-message --pattern "Hello from my LaunchPad" --probe <serial>`, then `frl restore <the backup folder it prints>`. frl edits TI's uart2echo, builds and signs it, programs it with the Wi-Fi Toolbox and reads the message on the probe's serial port. This chip cannot be read back, so the backup keeps the fuse report and the running program's first line, and the restore programs the image you named and checks that line. If you see `FRL-E053`, build or pick that image first. The chip must be activated already: frl never activates it. 3 of 3 runs on 2026-10-25, probe <probe serial>; `docs/frl.md`.

## Matter

### Does activating the chip lock the board to TI's example key?

Treat it as locked. The activation burns a key into the chip's fuses once and cannot be undone; this repo uses TI's example key (`sdk_example_key`), and every later erase and programming command names it, so the images programmed are signed with it. Whether the chip can switch to another key afterwards was not found out. Check the fuse state first (`get_fuse_data`, read-only) and activate only if it reports `Process is stopped. Life cycle OPERATIONAL is not valid.` Do not activate for connection failures or other errors. Source: `cc35x1/README.md`, steps 2 and 3.

### Which Apple hub does the Matter thermostat need, an Apple TV or a HomePod?

Apple Home does not control a Matter device without a hub. It was tested with an Apple TV. A HomePod is Apple's other hub; none was tried. Apple TV and iPhone models and software versions were not recorded.

### Is there a prebuilt Matter image, so you can skip the Docker build?

None is published. `cc35x1/matter/fetch_image.sh` only copies a finished build from this repo's build host to the Mac and rewrites its paths, so it is no download for you. Build with `build-thermostat.sh` (or `build.sh` for TI's light) on a Linux or Docker host. The warm build took 5 minutes 1 second; a cold one is an estimate of about 12 minutes. Source: [Matter README](matter/README.md).

### Apple Home says "Uncertified Accessory". Why, and is Add Anyway safe?

The warning is expected: the image uses Matter's test vendor ID `0xFFF1` and test credentials, so it is not a certified product. Add Anyway was tapped for boards built here, on a private network; what the warning guards against was not tested, so add only a board you built yourself. Source: `docs/experiments/2026-10-10-cc35x1-matter-thermostat.md`.

### How do you pair again after programming a new image?

The pairing is lost when the image is replaced, so add the board again. On TI's light, holding SW1 for 1 second wipes the board's old pairing and S1 restarts it; neither was tried on the thermostat image, where the board was erased and programmed again, then scanned within 5 minutes.

### Does the Matter thermostat work with Google Home or Alexa?

Unknown: only Apple Home was tried. Google's own page says a device with a test vendor ID needs a developer project (read 2026-10-10); that was not run. Source: `docs/experiments/2026-10-10-cc35x1-matter-thermostat.md`.

### Which Mac did the Matter steps run on? Apple Silicon or Windows?

An Intel Mac, macOS 15.7.9, with Toolbox 4.3.23. Apple Silicon and Windows were not run. The image builds on a separate Linux or Docker host, which was an Apple silicon Mac running OrbStack. Source: `cc35x1/README.md`.

### Why does `mac_paths.sh` say “signed component file not found”?

 The copied Matter `toolbox` folder is missing a file named in `tool_settings.json`. Copy the complete folder from the build’s `out/debug`, then rerun `cc35x1/matter/mac_paths.sh` from the repository root with that copied folder as its argument. The helper writes absolute paths only after every referenced file exists; it leaves any previous output unchanged on a validation error. It passed synthetic path tests and checks against two saved thermostat build folders. Those checks do not validate a fresh light build or program a board. See the [Matter light recipe](../docs/builds/matter-device.md).

## Wi-Fi

### The network-blocks build stops with "no network profile at build time" and never joins. What now?

The build joins nothing unless it has a network profile. Make a local file `cc35x1/netprofile.sh` (git ignores it) with `WIFI_SSID=` and `WIFI_PASSWORD=`. `HOME_SSID` and `WIFI_ENV` are no longer read. With a profile the image joins that one network and nothing else. Run it on a guest or isolated network only (2026-12-08).

### Does the Network Terminal keep your Wi-Fi password on the board?

No. `wlan_connect -s "<name>" -t WPA2 -p "<password>"` joined the network without storing a profile: `wlan_get_profile -i 0` to `-i 7` answered `invalid index`. If you add profiles, `wlan_del_profile -i 255` deleted all of them (`wlan_delete_profile success`). Run it before leaving the board. The password still shows in your terminal log if the terminal echoes your command, so scrub captured logs before sharing them.

### `ERROR rxData_DataPacketDisptcher(): Received VLAN packet - drop it` keeps printing after the join

Ignore it. It appeared with a router that sends VLAN-tagged packets; the join, ping and iperf all worked in spite of it.

### The CSI presence example never prints `DAP streaming ready`, so a script waits forever

Wait for `DAP inferencing ready` instead. Plugin 1.20's firmware prints `[CSI] DAP inferencing ready -- console input disabled, connect Edge AI Studio now`; the README quotes different words. Then send the start-streaming frame (`ED 08 00 9E`); the board answers with the same command byte and sends one result every 2 s.

### A build that takes the network name from the Mac never joins: `Timeout expired connecting to Network`

Type the network name yourself. On macOS 15, `ipconfig getsummary en0` prints the placeholder `<redacted>` as the network name for a program without Location access, so the board looks for a network called `<redacted>`. The console then shows only `[WLAN EVENT] Unexpected event [0x19]` (event 25, `WLAN_EVENT_CONNECT_PERIODIC_SCAN_COMPLETE`: a scan found no match) and gives up 16.2 s after the station starts. The chained demo then falls back to Bluetooth provisioning and advertises 0.2 s later (5 of 5 runs, 2026-10-25, `ports/wifi-provisioning-ble/README.md`).

### My Wi-Fi gets slow while a CC35X1 board runs a CSI (presence) program, and is fine when the board is unplugged

Ask the access point for fewer frames, or none, and test on a guest network. The cause, from the code and not from a packet capture: `Wlan_Set(WLAN_SET_CSI_SOLICITATION, ...)` makes the board ask the access point for a frame every `csiSolPeriod` milliseconds, and at 20 ms that is 50 exchanges a second all day, each one a frame to the access point, one back and an acknowledgement. TI's SDK documentation (`cc35xx-wlan-features`, "Channel State Information") describes solicitation as "requesting or triggering a transmission (such as a probe request) from a specifically targeted device" and says nothing about what it costs the access point or what period is sensible; the example uses 100 ms and TI's CSI example, as copied in `cc35x1/matter/thermostat/csi/csi_glue.c`, uses 7 ms (143 a second). Seen on one home network, three times on 2026-12-08: slow while the board ran, fine when unplugged, slow again when plugged back in. Other traffic the board had made the night before (DNS, SNTP, HTTP, TLS, mDNS, a ping every 0.2 s from the computer) was not ruled out by a test.

What to do: leave solicitation off unless you need it (whether CSI is delivered from the frames the board receives anyway, without `WLAN_SET_CSI_SOLICITATION`, and whether that is enough for your detector, is not measured here). If you need it, set `csiSolPeriod` to 100 to 255 ms: the field is one byte, so 255 ms (about 4 frames a second) is the slowest steady rate, and a value above 255 wraps (1000 becomes 232). For an average of 1 a second or less, enable it for a burst and disable it for a rest (for example 4 frames at 250 ms, then 3 s off); a detector that needs 10 or more frames in a second will not score at that rate. Print the rate at start-up in one line so it is never a surprise, and run the board on a guest or isolated network (next entry). If the network is already slow, unplug the board first: the slowness should go.

### How do I test a CC35X1 Wi-Fi build on a guest network, so a mistake cannot slow or break the main one?

Build the image with the board's network taken from a local file, and give the image an allow list. `cc35x1/netprofile.sh` is a small helper for build scripts: the network name and key come from a local file that git ignores (`network-profile.env` or `*.netprofile.env`; template `cc35x1/network-profile.env.example`; the helper refuses a file git tracks), with `WIFI_SSID=`, `WIFI_PASSWORD=` and optional `WIFI_ALLOW=<name>|<name>`. With no profile the image should join nothing and say so on the console. With one, the image joins only the names on its allow list, including a network saved in flash or sent over Bluetooth, so an image built for a guest network cannot join the main one. Use a real guest network or a spare access point; guest networks often isolate clients, which stops the board from reaching a test server on your computer, so put the computer on the same guest network. Do not flash a build whose profile names the network the household depends on. Not run on a board by the time of writing: the build side was checked (builds link, the no-profile and allow-list strings are in the image), not the join.

### `bleak` never finds the board, and never times out, on a Mac

Check the Mac first: `system_profiler SPBluetoothDataType | grep -E "State|Address"`. `State: Off` with `Address: NULL` means the Mac's Bluetooth controller is down; turn Bluetooth off and on in Control Center. Over SSH, macOS refuses Bluetooth with `Bluetooth is not authorized` until the app is allowed in Privacy & Security; run the client from a Terminal window instead (2026-10-25).

### How do I run `ble_wifi_provisioning` on the CC35X1, and what do a phone or `bleak` see?

Build and program TI's `ble_wifi_provisioning` example unchanged, then connect from a phone or a script. The board advertises as `TI CC3xxx`. TI's README has you install the "SimpleLink Connect" app, open the "Wi-Fi Provisioning Over BLE" service and enter the network name, security type and password (Wi-Fi SDK 10.20.00.39, read 2026-10-09). With `bleak` on a Mac the same service is `0xCC00`: write the network name to `0xCC01`, the password to `0xCC02` and the security type (`2` is WPA2) to `0xCC04`, then read `0xCC03`, which starts the connection and notifies the result. The serial log prints `WLAN CONNECT Requested` when it starts. The script route is in the [experiment](../docs/experiments/2026-10-09-cc35x1-ble-provisioning.md); the phone app was not used here. If `bleak` never finds the board, see [the Mac Bluetooth entry](#bleak-never-finds-the-board-and-never-times-out-on-a-mac) above.

### Why was a provisioning run discarded for stale serial text, and how do I avoid it?

Reset the board and open a fresh serial capture before each run, and count only text that follows `WLAN CONNECT Requested` in that capture. Of three runs, two were kept and one was discarded because the serial port still held text from before the run (results row `wifi-ble-provisioning`, 2026-10-09). The exact text was not saved, so what it looked like is unknown.

### How long does BLE Wi-Fi provisioning take on the CC35X1?

About 7.13 s from the connect request to an IPv4 address, and 16.5 s and 17.8 s from board reset to an IP address (about 9 s of that is start-up and advertising). The 7.13 s, the 6.26 s notification, the 16.5 s and 17.8 s and the start-up figure are in `data/results/cc35x1.csv`; no log was kept. That most of the 7.13 s is the Wi-Fi join is inferred from a 0.09 s Bluetooth write and a 5.74 s Network Terminal join, not timed.

### The presence-lab image prints `Timeout expired connecting to AP` and never joins, while Sparky joins the same network.

Cause not found; the next try is `wlan_set_con_policy`, then `wlan_scan -n 30` after a few seconds, then comparing the two images' Wi-Fi setup code. Seen 2026-11-08 with `frl_presence_lab`: after `wlan_start` and `wlan_sta_role_up`, `wlan_connect -s "<network>" -t WPA2 -p <password>` ends in `WLAN_EVENT_CONNECT_PERIODIC_SCAN_COMPLETE` then the timeout, with WPA2, WPA2/WPA3, WPA3 and WPA2_PLUS alike, and a one-shot `wlan_scan` lists nothing; the Sparky image joins the same network in about 6.5 s. The lab image prints country code WW and runs a one-shot scan policy. Compare the two images' Wi-Fi setup code before anything else. Put Sparky back with its bundle's RESTORE.md (erase first).

### `Wlan_Stop(TRUE)` returns -1 and the next `Wlan_Start` fails. How do I stop the radio?

Call `Wlan_Stop(0)`. Run on 2026-12-31 (Wi-Fi SDK 10.20.00.39, TI Arm Clang 5.1.1.LTS). In Wi-Fi SDK 10.20.00.39 bit 0 of the argument means recovery, which the function refuses: it returns -1 and the driver stays started (`wifi_stack/app_entry/wlan_if.c`, read from source). On an LP-EM-CC35X1, `TRUE` returned -1 in 3 of 3 runs, and in an earlier run the start that followed failed. With `Wlan_Stop(0)`, 20 stop and start cycles passed in each of 3 runs, about 0.5 s each. TI's `mqtt_client` demo passes `TRUE`; its stop path was not run here (`docs/research/forum-queue/evidence/2026-12-31-cc35x1-reconnect/logs/run1.log` to `run4.log`).

### The board has no saved Wi-Fi networks, but counting `Wlan_ProfileGet` results says 11. Why?

Check the name length as well as the return code. Run on 2026-12-31 (Wi-Fi SDK 10.20.00.39, TI Arm Clang 5.1.1.LTS). `WLAN_MAX_PROFILES` is 5. On an LP-EM-CC35X1, indexes 0 to 4 returned an error for an empty slot, and indexes 5 to 15 returned 0 with a name length of 0 (3 of 3 runs). Suspected cause: the error is cut to 16 bits in `CME_GetProfile`; read from source, not proven (`docs/research/forum-queue/evidence/2026-12-31-cc35x1-reconnect/logs/run2.log` to `run4.log`).

### `Wlan_Connect` to a network that is not there never reports a failure. What should the program do?

Time the attempt yourself, call `Wlan_Disconnect`, wait, and try again. Run on 2026-12-31 (Wi-Fi SDK 10.20.00.39, TI Arm Clang 5.1.1.LTS). In 40 s the only events were periodic scan reports about every 10 s, with no connect and no disconnect event (4 of 4 runs). `Wlan_Disconnect` then gave one disconnect event with reason 200, and the next `Wlan_Connect` returned 0. No run here joined a network (`docs/research/forum-queue/evidence/2026-12-31-cc35x1-reconnect/logs/run1.log` to `run4.log`).

### The access point went away and the board never came back. Is that a fault?

No. An application that uses `Wlan_Connect` has to call it again. Source read on 2026-12-31. Read from the SDK 10.20.00.39 source, not run: on a disconnect the stack forgets the network given to `Wlan_Connect`. It searches again by itself only for saved profiles (`Wlan_AddProfile`, written to flash) with the auto connect policy on. Loss of a real link was not tested (`docs/research/forum-queue/evidence/2026-12-31-cc35x1-reconnect/expectations.md`).

## MQTT and Home Assistant

### The board never connects to my MQTT broker: `MQTT EVENT: CONNACK` never prints

Use a broker that accepts anonymous clients, or add a username and password to the firmware yourself. In `mqtt_settings.h` the SDK 10.20.00.39 `mqtt_client` example sets `MQTT_CLIENT_USERNAME` and `MQTT_CLIENT_PASSWORD` to `NULL` and points at a public broker, so it cannot log in to a broker that requires one. Mosquitto 2 also refuses anonymous clients from other computers until its config has `listener 1883` and `allow_anonymous true`. The refusal case was read from the source; a refused connection was not run on the board. Source: `cc35x1/mqtt-test/README.md`.

### Home Assistant shows "Configure MQTT device details" and a second, empty device appears

Close the form with the X; the board adds itself. That form adds a device by hand, so filling it in creates a second device with no sensors next to the one the board announces. Observed 2026-10-09, not saved except as a screenshot of the form. Source: `cc35x1/mqtt-test/WALKTHROUGH.md`.

### The temperature the board reports is warm, 32 degC in a cooler room

Treat the reading as a board temperature, not a room temperature. The example reads two bytes from the TMP107 at address 0x48 and prints only the first as degrees C (`temperature = (rxBuffer[0])` in `mqtt_client_app.c`). The sensor sits on the board beside the chip. Neither was checked against a reference thermometer. Observed 2026-10-09, not saved.

### The accelerometer shows only raw numbers such as 243, 5 and 28 and never changes in g

Read the values as raw register bytes. The example reads one byte from the BMA456 X, Y and Z registers (0x13, 0x15, 0x17) into a `uint8_t` and prints it, so it is the first byte of each axis, not a reading in g. Our `mqtt-ha/build.sh` keeps that value per axis and publishes it with the unit "raw". Observed 2026-10-09, not saved. Source: `cc35x1/mqtt-ha/build.sh`.

### My MQTT request script prints `replies 0` or a loss above 0

Check the broker address on line 2 of `request_reply.py`, then that the board printed four `SUBACK` lines after `MQTT EVENT: CONNACK`. The script waits at most 4 s for each reply (or the gap between requests, if shorter: 1 s in the first run), counts a request with none as lost, and counts a reply that arrives after that as unsolicited. The script ships with the placeholder `<broker address>`. The hour run lost none of 720. Source: `cc35x1/mqtt-test/request_reply.py`.

### TI's `mqtt_client` demo has no TLS: how do I connect to a broker over TLS?

Use mbedTLS on sockets, the way `ports/mqtt-tls-cc35x1/` does, with the CA pinned in the image and the host name checked. The demo's `mqtt_settings.h` has an address, a port, a user name and a password and nothing for TLS. Built 2026-12-14 (1,205.9 kB of flash, 473.1 kB of RAM); not run on the board.

### `MQ: tls handshake refused rc=... verify=0x...` on the real broker port: what now?

The CA in the image is not the one that signed the broker's certificate, or the clock is off (this port sets it from the build date, no SNTP). Rebuild after making the certificates with `portability/net-blocks/server/make_certs.sh`. The message text is from `ports/mqtt-tls-cc35x1/mqtt_tls_app.c` line 103; it has not printed on a board. On a Mac, a wrong CA gave `unable to get local issuer certificate` (verify code 20) in `ports/mqtt-tls-cc35x1/logs/host-wrongca.log`.

## Over-the-air update

### The OTA example's menu says `Invalid input` or `Invalid choice` right after a number

Send only a carriage return after each answer, not a carriage return and a line feed. The example reads the line feed as an empty answer to the next prompt.

### In `Show components in flash`, slot 2 shows `FAILED`. Can you still update?

Yes, after cleaning the slot: menu `3`, then the slot number (5 for the vendor image). It erases the slot, which takes about 20 seconds, and the state becomes `READY`. A board programmed through the Toolbox starts with its second slots in `FAILED`.

### After the update reboots, nothing prints on the serial port

The new image is running and has no serial output (TI's blink does not). Use an update image that prints, such as `uart2echo`. If you reset the board without accepting the trial, the bootloader goes back to the OTA app and prints `STAGED updates found after unexpected reboot`.

## Timing

### `DWT->CYCCNT` reads 0, so CoreMark prints `ERROR! Must execute for at least 10 secs`

Time the run with the FreeRTOS tick instead. With `DEMCR.TRCENA` set, the Cortex-M33 cycle counter still read 0 in a program loaded by the Toolbox. FreeRTOS's tick is 1 ms here, so an 11 second run is good to about 0.01 percent. This repo's port, `cc35x1/coremark/core_portme.c`, falls back to the tick when the counter reads 0. CoreMark's four checksums still match.

### The link stops with `uxTaskGetStackHighWaterMark` under `undefined ... first referenced` and `error: unresolved symbols remain`

Measure the stack by painting it instead. The FreeRTOS kernel the Wi-Fi SDK 10.20.00.39 links is prebuilt without `INCLUDE_uxTaskGetStackHighWaterMark`, so a thread cannot ask for its own high-water mark. Fill the stack below the thread's first frame with a known word before the work, then find the deepest word that changed; `cc35x1/bench/voicefe/run.c` does it in eight lines (2026-10-26).

### Signing fails with `Failed to execute script 'simplelink-wifi-toolbox'`, or the link step prints `Terminated: 15`

Free disk space and rerun that example. With about 500 MB free the Toolbox's signing step and the linker stopped with those messages and nothing about disk. Two of 11 builds in a batch hit it on 2026-10-24 and passed once space was back. Delete each example's build folder after programming it.

### The network-blocks link fails with `cannot find file ... psa_crypto.a`, an unresolved `lwip_rand`, or a wrong argument count for `mdns_resp_add_netif`

Do not add `mbedtls.a` by hand: the SysConfig link list already has it. Define `lwip_rand` yourself (a counter is enough), and pass the TTL: `mdns_resp_add_netif` takes 3 arguments and `mdns_resp_add_service` takes a TTL before the text callback (8 arguments) in this lwIP. Page: `portability/net-blocks/README.md`. The exact `lwip_rand` linker line was not saved.

### A TLS certificate check on the CC35X1 fails with no clock

Set the clock from SNTP before the handshake (`clock_settime`). In the 2026-12-05 run mbedTLS saw the SNTP time (`mbedtls_time=1796499413`, year 2026) and the good certificate gave 200; the wrong host name and another CA's certificate were refused. A run with the clock unset was not made.

### The console prints `ERROR rxData_DataPacketDisptcher(): Received VLAN packet - drop it` during the network-blocks run

Ignore it for these tests: it appears in `portability/net-blocks/logs/before-fix-2026-12-05-console.log` beside passing HTTP lines. The cause was not investigated.

### The image preflight refuses a single-slot image for this board

If `python3 tools/preflight_image.py cc35x1 <image.out>` prints `REFUSE (c) linker map ... describes 6256 kB of flash; this chip has 2696 kB`, update the repo and run it again. The check used to compare the map with the two-slot layout of the OTA example (2696 kB per slot), which refused every valid single-slot image (6256 kB, the Doom builds and the CSI program). It now takes the layout from the image's own map and the limit from the 8 MB external flash, and it still refuses a map bigger than 8 MB or a segment outside the slots its own map declares. A single-slot image goes on with `full_flash_erase` then `programming`. Before flashing one, check that the signed bundle of the image now running is saved, because this chip cannot be read back; the board runs Sparky 0.0.33.0 and its bundle restores it (banner `0.0.33.0`, checked 2026-11-08 at 115200 after a reset).

## Bluetooth LE serial (Zephyr port)

Problems seen with `ports/ble-uart-cc35x1/`, a Nordic UART Service echo on TI's Zephyr (tag `v4.4.0-ti-01.01.00.02`).

### The console stops after `received ROM init complete.....` and `main()` never runs on a Zephyr image

Build with the board's `lp_em_cc35x1_8m.overlay` (`-DEXTRA_DTC_OVERLAY_FILE`); with it the same image booted. Suspected: the default device tree describes a smaller flash layout than the 8 MB layout the Toolbox image set writes; not isolated by a trace. Source: `ports/ble-uart-cc35x1/logs/console-boot-radio-stall.txt`, `ports/ble-uart-cc35x1/build.sh`.

### `osi_filesystem: NVS mount failed: -45` then `fs_nvs: NVS not initialized` at boot

The port's `nvs_prepare` erases that 32 kB partition (the start of `flash2`) when the mount fails, so check your flash overlay before you use it on another layout: a different layout puts the erase on other data. Suspected: bytes an older image left in the radio driver's NVS partition; flash was not dumped. Source: `ports/ble-uart-cc35x1/logs/console-boot-nvs-error.txt`, `ports/ble-uart-cc35x1/app/src/main.c`.

### A Bluetooth scan shows the board as "TI CC3xxx" while the advertisement says `FRL NUS CC35X1`

macOS shows the name from its cache. Match on the advertised name or on the service UUID. Source: `ports/ble-uart-cc35x1/logs/run1.txt`, `ports/ble-uart-cc35x1/host/nus_test.py`.

### The UART console loses bytes while a Bluetooth central streams data through the NUS echo

At 115200 baud the console carries about 11.5 kB/s, so a 20 kB/s stream is partly dropped from the console and not from the echo. Expect about 57 percent of the bytes on the console in a fast run (115.4 of 202.0 kB in run 1; `echo_drop=0`). Source: `ports/ble-uart-cc35x1/logs/console-run1-nus-lines.txt`.

## TI's Zephyr samples (Wi-Fi shell and Bluetooth peripheral)

Run on 2026-12-31 on an LP-EM-CC35X1 (CC3551E chip, 8 MB flash) with an LP-XDS110ET probe and an Apple silicon Mac, using the `lp_em_cc35x1/cc3501e` target. The `cc3551e` target and a CC3501E chip were not run.

### Which TI Zephyr tag builds the CC35XX samples, and why does the build stop with `the following arguments are required: --device`?

Use the tag `v4.4.0-ti-01.01.00.02` in `TexasInstruments/zephyr`. The tag is not in `TexasInstruments/simplelink-zephyr`, and `west init` on that repository's `v4.4.0-ti-10.10` stopped. You need `west`, Zephyr SDK 1.0.1 and TI's SimpleLink Wi-Fi Toolbox (a ti.com download) on `PATH`. With Toolbox 4.3.23 the image step after linking stops with that error, and one `sed` line fixes it. Run from an empty folder:

```
west init -m https://github.com/TexasInstruments/zephyr --mr v4.4.0-ti-01.01.00.02 --clone-opt=--depth=1 ws
```

```
cd ws
```

```
west update --narrow -o=--depth=1 hal_ti cmsis_6 mbedtls tf-psa-crypto
```

```
pip install -r zephyr/scripts/requirements-base.txt
```

```
sed -i.bak 's/flash-images-builder /flash-images-builder --device CC35XXE /' zephyr/soc/ti/simplelink/cc35xxe/toolbox.cmake
```

The build command for an 8 MB board is in the next entry. Source: `docs/research/forum-queue/evidence/2026-12-31-cc35-zephyr-manifest/how.md`.

### `west build` and programming succeed, but my CC35XX board still runs the old image. Why?

The plain Zephyr build selects a 4 MB flash profile (`is25wj032f`). On a board already laid out for 8 MB, it puts the application at an address the layout does not start from. The Toolbox reports no error and the old image keeps booting (Wi-Fi shell and Bluetooth builds, 3 resets each). Build with the 8 MB profile and the 8 MB overlay; the two were changed together, so which one is needed alone was not tested.

```
S=zephyr/samples/net/wifi/shell
```

```
F=$PWD/$S/boards/lp_em_cc35x1_cc3551e
```

```
west build -b lp_em_cc35x1/cc3501e $S -- -DEXTRA_CONF_FILE=$F.conf -DEXTRA_DTC_OVERLAY_FILE="$F.overlay;$PWD/zephyr/boards/ti/lp_em_cc35x1/lp_em_cc35x1_8m.overlay" -DCONFIG_CC35XXE_FLASH_PROFILE_IS25WJ064F=y
```

For the Bluetooth peripheral sample, set `S=zephyr/samples/bluetooth/peripheral`, set `F` again and add `-p always` to `west build`. Without the `cc3551e` conf and overlay the Wi-Fi shell links with no TI Wi-Fi driver. Program from the build folder, naming your probe's serial number:

```
cd build
```

```
simplelink-wifi-toolbox programmer -i XDS110 -param1 <probe serial> programming --tool_settings $PWD/zephyr/flash/tool_settings.json
```

This writes the application only, so the board needs a matching 8 MB layout already. `west flash` runs the same command with `-param1 auto`, which picks a probe for you; `west flash` itself was not run, and neither was a blank board. Result with these builds: the Wi-Fi shell gave a prompt in 3 of 3 resets and `wifi scan` returned 15, 14 and 16 results in about 3.8 s; the Bluetooth peripheral advertised in 3 of 3 resets and a Mac saw its service UUID. Resets came from the probe, not power cycles. No Wi-Fi join and no Bluetooth connection were tried. Source: `docs/research/forum-queue/evidence/2026-12-31-cc35-zephyr-manifest/run/how.md`.

### `bt_settings: settings_subsys_init failed (err -45)` on the Zephyr Bluetooth sample. What do I do?

Erase the `storage` and `wifi-nvs` flash partitions, then reset. This erases whatever is saved in them. Most likely cause: the images built with the 4 MB profile had been written over that region. On the LP-EM-CC35X1 the sample failed in 3 of 3 resets before the erase and advertised in 3 of 3 after it. To erase them, run a Zephyr app with `CONFIG_FLASH=y` and `CONFIG_FLASH_MAP=y`, built with the same profile and overlay as above, that includes `zephyr/kernel.h` and `zephyr/storage/flash_map.h` and runs this once for `storage_partition` and once for `wifi_nvs_partition`. `rc=0` means erased (`docs/research/forum-queue/evidence/2026-12-31-cc35-zephyr-manifest/run/logs/erase-nvs-main.c`).

```c
const struct flash_area *fa;
if (flash_area_open(FIXED_PARTITION_ID(storage_partition), &fa) == 0)
    printk("erase rc=%d\n", flash_area_erase(fa, 0, fa->fa_size));
```

## Mistakes to avoid

Entries tagged Our mistake are ones where the run did something wrong, such as relative paths in `tool_settings.json` and reading the serial port at the wrong baud. Check those first when something fails.

### The LP-XDS110ET reads 0.000 mA with etcap.py

The probe's TGT VDD switch is on External, so the board takes its supply from somewhere else and no current flows through the meter. Set TGT VDD to XDS110 and remove any other supply from the board, then capture again with `python3 tools/energytrace/etcap.py --serial <probe serial> --seconds 10`. The probe's three calibration points still read in this state (`docs/experiments/2026-12-21-energytrace-native-usb/hdr1.json`).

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
