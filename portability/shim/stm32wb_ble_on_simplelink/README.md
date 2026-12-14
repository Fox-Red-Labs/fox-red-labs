# ST BLE applications on the LP-EM-CC2340R5 and LP-EM-CC2755P10

Terms: [vocab](../../../docs/vocab.md). 1 kB = 1,024 bytes. Checked 2026-12-08 with SimpleLink Low Power F3 SDK 9.21.00.36 LTS, SysConfig 1.28.0 and TI Arm Clang 5.1.1.LTS on an Intel Mac, one LP-EM-CC2340R5, and the Mac as the Bluetooth client (bleak). **The LP-EM-CC2340R5 runs both applications. The LP-EM-CC2755P10 is builds only.**

**What it is.** ST's BLE applications for the STM32WB (`BLE_p2pServer`, `BLE_HeartRate`) compile and link for the two TI boards with **0 lines changed** in ST's application files, ST's BLE middleware and ST's sequencer. The layer replaces the one thing that is chip-specific: the mailbox to the STM32WB's second core. TI's BLE stack plays that second core, in the same chip. Map of every call: API-MAP.md. Traps found: [FAQ.md](FAQ.md).

## Results on the LP-EM-CC2340R5

| Test | Result | Log (`logs/board-2026-12-08/`) |
|---|---|---|
| `BLE_p2pServer`, `host/p2p_test.py`, 3 runs | 54 of 54 checks pass: name `P2PSRV1`, ST's manufacturer header `01 83`, service `FE40` with the LED (`FE41`, read and write without response) and button (`FE42`, notify, with a client configuration descriptor, the setting a client writes to turn notifications on) characteristics in ST's order, LED write on and off with the red LED pin (DIO14) read back on the console, button notifications `01 01` and `01 00`, ATT MTU exchange event, connection update (one request per run: interval 804, 48 and 804 units of 1.25 ms, which is 1,005 ms, 60 ms and 1,005 ms, each applied), disconnect and advertise again | `p2p-final.log` |
| `BLE_HeartRate`, `host/hr_test.py`, 3 runs | 36 of 36 pass: name `HRSTM`, body sensor location `04` (hand), 8 notifications in 8.5 s, interval between notifications: run means 1.016, 0.994 and 1.003 s, shortest 0.900 s, longest 1.110 s, 7 bytes each, flags `1F`, heart rate 65 to 72, energy expended up by 5 a second, RR interval `0400`, control point write `01` resets the energy expended (0, then 5) | `hr-final.log` |
| Default image (no test options), flashed, scanned and connected once | advertises `P2PSRV1`; an LED write turns the red LED pin on (debugger read of the GPIO output register during the link: `0x0010E040`, bit 14 set; no read before the write is saved) | `default-build-scan.log`, `default-build-connect.log`, `default-build-dout.log` |
| Host test of the command interpreter and the event translators, on the Mac | 39 checks, 0 failed (28 before) | `../host-test-vctrl-2026-12-08b.log` |
| Expectation, written from ST's source before the runs | `EXPECTATION-board-2026-12-08.txt`; two lines were wrong (body sensor location is 04, not 02; ST's configuration has no OTA characteristic) and the file says so | |

Nobody touched the board. The button is pressed by a build option: the application's own button callback is called from a timer (`FR_PB_SCRIPT=6`: SW1 every 6 s; `FR_PB2_SCRIPT=14`: SW2 once, 14 s after each link comes up). The LED is read back on the console: the layer prints the GPIO output register's bit 14 after every `BSP_LED_On` and `BSP_LED_Off` (`@led ... want 1 ... 1`).

### Memory, measured at run time (`ST_CONSOLE` prints the marks every 5 s; the lowest of 10 to 17 samples over three links)

| | `BLE_p2pServer` | `BLE_HeartRate` |
|---|---|---|
| FreeRTOS heap, default size | 12.5 kB (TI's example has 19.3 kB) | 12.5 kB |
| Heap peak used | 11.7 kB (800 B never used) | 11.7 kB (848 B never used) |
| ST task stack (480 words, 1.9 kB) | 1.5 kB used | 944 B used |
| Least free stack of TI's BLE, app, timer and idle tasks | 576, 680, 276, 92 B | 576, 672, 276, 92 B |
| Default image | flash 210.9 kB, RAM 30.4 kB, **5.6 kB free** | flash 196.4 kB, RAM 29.3 kB, **6.7 kB free** |
| Image with `ST_CONSOLE` and both scripts | flash 212.4 kB, RAM 30.6 kB, 5.4 kB free | flash 197.9 kB (console only), 6.5 kB free |

The first build's linker map said "free 206" bytes of RAM: that was a link of an image that could not start, because ST's mailbox buffers sat in flash (FAQ). **ST's `app_conf.h` is not edited.** RAM comes from TI's SysConfig and the layer's own files: the FreeRTOS heap (19.3 kB to 12.5 kB, because the peak is 11.7 kB), the ST task stack, the layer's pools (`ST_MAX_CHR`, `ST_TS_MAX`, `ST_EVT_COUNT`), and a wrapper that compiles ST's unchanged `app_entry.c` with one macro replaced (`st_app_entry_wrap.c`: `CFG_TLBLE_EVT_QUEUE_LENGTH` 5 to 1, saves about 1.0 kB: an estimate from the buffer sizes, not saved in a map), passed through the build, not through ST's file.

### Fixed in the layer, found by the board runs (FAQ has each with its log)

1. ST's linker sections (`MB_MEM1`, `MB_MEM2`, `BLE_DRIVER_CONTEXT`, `SYSTEM_DRIVER_CONTEXT`) went to flash: a hard fault in the start-up code.
2. `printf` of ST's traces went to the debugger console through TI's C library and stopped ST's task.
3. Command responses were taken from a four-event pool and never returned, so a later command waited for ever (which command stalled is not in a saved log).
4. A 16-bit read of an odd address in the appearance update: hard fault on the Cortex-M0+.
5. The layer freed each command twice (TI frees it after the callback).
6. ST's sequencer spun at the BLE task's priority while it waited: with the console off the first command never ran.
7. ST's heart rate service needs the client-configuration event whatever the event mask, and a write-request-and-wait event for its control point.
8. New ST event codes delivered to `SVCCTL_App_Notification`: `ACI_ATT_EXCHANGE_MTU_RESP` 0x0C03, `ACI_GAP_PAIRING_COMPLETE` 0x0401, `ACI_GAP_PASS_KEY_REQ` 0x0402 (and `aci_gap_pass_key_resp` reaches TI's passcode response), `ACI_L2CAP_CONNECTION_UPDATE_RESP` 0x0800 (also when the central, the device that starts the link and here the Mac, refuses, or ST's application never asks again), `ACI_GATT_WRITE_PERMIT_REQ` 0x0C13. MTU exchange and connection update ran on the air; pairing and passkey only in the host test.

## Not done, or builds only

- **Pairing and passkey on the air: not run. Tag: Third-party behavior.** macOS shows a pairing dialog for ST's configuration (display and yes/no input, man-in-the-middle protection required) and bleak cannot start a pairing, and no one was at the Mac to answer the dialog.
- **A connection update from about 1 s to a 50 ms request dropped the link. Tag: Unknown (suspected: the Mac as central did not follow the 50 ms request).** The disconnect reason was 0x08 (supervision timeout: the link ends when no packet arrives within the agreed time) in one log, `p2p-sw2-experiment.log.console`. It holds two update requests about 10 s apart, at 13.21 s (interval 800 units of 1.25 ms) and 23.92 s (40 units, which is 50 ms). The disconnect with reason 0x08 is printed at 23.92 s, in the same 10 ms as the second request. One request per link works (the final log: interval 804, 48, 804 units, the 48 units being 60 ms). Cause not found.
- **Write requests the application may refuse. Tag: Our mistake.** (ST's write-request-and-wait event mask): the write is accepted first and ST's application is told after, so its `aci_gatt_permit_write` answer cannot veto it. ST's heart rate application refuses only control point values other than `01`.
- **After a disconnect. Tag: TI example default.** After each disconnect the console shows two `adv_started` lines (both `adv_len` 26): 0.1 to 0.2 s apart in `p2p-final.log.console` (0.20, 0.20 and 0.11 s), 4.8 to 5.1 s apart in `p2p-sw2-experiment.log.console` and `p2p-no-sw2-attempt.log.console`. Name first and manufacturer data later was seen in a scan, not saved. Each advertising restart rebuilds TI's advertising set (the advertising data and settings the stack holds for one advertisement).
- **ST's manufacturer-data address bytes differ from the on-air address. Tag: Unknown (suspected: the mapping of ST's device-number words to TI's address).** The bytes are identical within one log and differ between logs (each flash): `723e8a5690` in `p2p-final.log`, `434623afd8` in `p2p-sw2-experiment.log`, `414cf1805b` in `p2p-no-sw2-attempt.log` and `4c20ca7bdf` in `default-build-scan.log`.
- **Not implemented. Tag: Our mistake.** Peripheral role only; ST's central calls are not implemented. The 2M PHY request and the end-of-radio-activity event are not forwarded. No low-power sleep beyond FreeRTOS idle. STM32WBA is counted (compile numbers) only. STM32WL sub-GHz and Wi-Fi are scoping only: SCOPE-WL-WIFI.md.
- **LP-EM-CC2755P10: builds only** (the board was not used). Final build (`logs/board-2026-12-08/sizes-2026-12-08b.txt`): p2pServer 228.1 kB flash and 88.5 kB RAM, HeartRate 87.3 kB RAM; no HeartRate flash figure was recorded for the final build. The first build (`logs/sizes-2026-12-08.txt`, before the mailbox sections moved to RAM) gave p2pServer 228.8 kB flash and 87.4 kB RAM, HeartRate 214.7 kB flash and 86.5 kB RAM; `data/results/cc2755p10.csv` and the ports table hold those first-build figures. Its linker file gets the same four section rules.

Wireless corpus (`CORPUS-wireless.md`, builds only): **863 of 1,780 files compile unchanged and 679 link** (STM32CubeWB 180 of 492, STM32CubeWBA 396 of 675, eight third-party projects 287 of 613). `BLE_p2pServer`'s application files: 4 of 4. The 793-file HAL corpus is unchanged.

## Build

```bash
./fetch.sh <scratch folder>          # ST's sources at pinned commits, about 1.2 GB; nothing is copied into the repository
ST_ROOT=<scratch folder> ./build.sh cc2340r5 p2pServer     # or cc2755p10, or HeartRate
```

The script copies TI's `basic_ble` example, swaps its application layer for the layer's files and ST's, and runs TI's makefile. Output: `<scratch>/build-<board>-<app>/st_<app>_<board>.hex` and `.out` (`frl flash` takes the `.out`). The last line it prints is the number of lines changed in ST's files: 0.

### Test options (environment variables of `build.sh`; none by default)

| Option | What it does |
|---|---|
| `ST_CONSOLE=1` | Console on the LaunchPad kit's serial port (115200 8N1, the example's display UART): ST's own trace (`APP_DBG_MSG`), one line per layer event, the red LED pin after each LED call, and every 5 s the heap, the ST task stack and each task's least free stack |
| `FR_PB_SCRIPT=<s>` | SW1 pressed every `<s>` seconds through `HAL_GPIO_EXTI_Callback` |
| `FR_PB2_SCRIPT=<s>` | SW2 pressed once, `<s>` seconds after each link comes up |
| `ST_DEFS="-DX=1"` | Extra defines for ST's files and the layer |
| `ST_SC_HEAP=<n>`, `ST_STACK_WORDS=<n>` | FreeRTOS heap bytes (CC2340R5 default `0x3200`) and ST task stack words (CC2340R5 480, CC2755P10 768) |

## How the board run goes

`frl backup`, `tools/preflight_image.py cc2340r5 <.out>`, `frl flash` (no timeout wrapper), then, with a Python that has bleak installed, `python host/p2p_test.py --console /dev/cu.usbmodem<probe serial>1 --runs 3 --log run.log` (or `host/hr_test.py`). `xds110reset -s <serial>` (in CCStudio's `ccs_base/common/uscif/xds110`) resets the board through the probe so a capture starts before the boot lines. The tests read the console, not the debugger, during a link (a debugger read during a link is not known to be safe: [cc2340r5 FAQ](../../../cc2340r5/FAQ.md#can-a-debugger-read-of-memory-drop-a-bluetooth-link-on-the-cc2340r5)). Restore with `frl restore` at the end (`logs/board-2026-12-08/restore-2026-12-08.txt`).
