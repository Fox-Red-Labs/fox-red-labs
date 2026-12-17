# LP-EM-CC35X1 as a Bluetooth LE serial bridge (Nordic UART Service)

**Status: Works**, with the limits below. A Nordic UART Service (NUS, the Bluetooth LE serial profile phone terminal apps speak) peripheral runs on the LP-EM-CC35X1 on TI's Zephyr. A Mac running the Python library `bleak` wrote 200 random 1 kB blocks to it in each of 3 runs and read them back as notifications: 600 of 600 matched by CRC32, plus 300 of 300 20-byte round trips. Every byte written also appears on the UART console.

| Measure (Mac, ATT MTU 247, 15 ms connection interval) | Result |
|---|---|
| 20-byte round trip | 59.8 ms (middle of the three run medians 59.4, 59.8, 59.9) |
| Echo throughput, each way | 19.17 to 20.17 kB/s (153.4 to 161.4 kbit/s); 1 kB = 1000 bytes here |
| Connect to notifications on | 1.154 to 1.243 s |
| Flash image | 718.3 kB (`zephyr.bin`); 1 kB = 1,024 bytes elsewhere on this page |

ATT MTU is the largest packet the link carries; the connection interval is how often the two radios exchange data; a notification is a message the board pushes. Terms: [vocab](../../docs/vocab.md); [board FAQ](../../cc35x1/FAQ.md). Checked 2026-12-14 on a Mac (arm64), macOS 26.5.1, LP-EM-CC35X1 on an LP-XDS110ET, TI's Zephyr tag `v4.4.0-ti-01.01.00.02`, Wi-Fi SDK 10.20.00.39, SimpleLink Wi-Fi Toolbox 4.3.23 (`logs/size.txt`, `logs/tool-versions.txt`).

## Safety: this image erases 32 kB of flash at boot

`nvs_prepare` in `app/src/main.c` runs at every boot. It tries to mount the radio driver's NVS store (a small key-value store in flash). If the mount fails, it erases `0x8000` bytes (32 kB) from the start of the `flash2` device tree node, the partition named `wifi-nvs` by the board overlay `lp_em_cc35x1_8m.overlay`. The build adds that overlay (`build.sh`). It lives in your Zephyr workspace, not here; its address is what your copy says. If you use another flash layout, read that overlay first: a different layout puts the erase on other data.

The program on this chip cannot be read back, so there is no backup to take with a tool. Before step 3, keep the signed bundle (the `toolbox/` folder with its `tool_settings.json`) of the image the board runs now: programming that bundle again is the only way back ([board FAQ](../../cc35x1/FAQ.md)).

## Steps

You need the west workspace (Zephyr's build workspace) for TI's tag with the Toolbox patch to `toolbox.cmake` (it adds the `--device` argument for Toolbox 4.3.23; this folder does not hold the patch), the arm-zephyr-eabi toolchain, and `pip install bleak pyserial` on the Mac.

1. Build. Set `WS`, `TC`, `VENV`, `OUT`, `SDK`, `TB` and `SDKFLOW` as the header of `build.sh` says, then run `ports/ble-uart-cc35x1/build.sh`. It prints `tool_settings: <output folder>/full-nus/toolbox/tool_settings.json`. The script sets `CPATH` to the TI HAL's hostap folder so the C library files find `ti_config/build_configs.h` (reason in the script's comment; no build log is kept).
2. Check the image: `python3 tools/preflight_image.py cc35x1 $OUT/nus/zephyr/zephyr.elf`. It must print SAFE.
3. Flash (rewrites the board's flash set): `simplelink-wifi-toolbox programmer -i XDS110 -param1 <probe serial> programming --tool_settings $OUT/full-nus/toolbox/tool_settings.json`. It took 37 s (`logs/flash-try4.log`). Then `xds110reset -s <probe serial>`. A `-615` connect error is cleared by a 30 s power cycle of the board's hub port (`cc35x1/FAQ.md`).
4. Read the console: `python3 ports/ble-uart-cc35x1/host/boot_capture.py <probe serial> 8 boot.txt` resets the board and writes 8 s of the 115200 console. Expect, as in `logs/console-boot-ok.txt`:
   ```
   [nus] ready
   [nus] advertising FRL NUS CC35X1 (0)
   ```
5. Test from the Mac: `python3 ports/ble-uart-cc35x1/host/nus_test.py --console /dev/cu.usbmodem<probe serial>1 --console-log nus-console.bin`. Expect a last line like this one from `logs/run1.txt`:
   ```
   RESULT PASS ping 100/100 blocks 200/200 mtu 247 connect_s 1.154
   ```
6. Next: write bytes to the RX characteristic `6E400002-B5A3-F393-E0A9-E50E24DCCA9E` of service `6E400001-B5A3-F393-E0A9-E50E24DCCA9E` and watch them return on TX `6E400003-B5A3-F393-E0A9-E50E24DCCA9E` and on the console.

## Source and license

`app/src/main.c` is a changed version of Zephyr's `samples/bluetooth/peripheral_nus` in TI's tag; its header says "Apache-2.0, Croxel". The two board files are the ones Zephyr's Bluetooth peripheral sample uses for this board; the `.overlay` header reads Copyright 2025-2026 Conclusive Engineering Sp. z o.o., Apache-2.0, and the `.conf` has no header. The headers are kept as they were. No other upstream source is copied.

## Measurements

Method: `host/nus_test.py`, one Mac with the board beside it (distance not measured), 3 runs of 100 pings (20 random bytes written without response, wait for the same 20 back), then 200 blocks of 1 kB in 244-byte chunks. The console line `conn interval 12 x 1.25 ms, latency 0, mtu 247` is in `logs/console-run*-nus-lines.txt`.

| Measure | Run 1 | Run 2 | Run 3 |
|---|---|---|---|
| Ping round trips matching | 100 of 100 | 100 of 100 | 100 of 100 |
| Ping median, p95, min (ms) | 59.8, 89.8, 28.8 | 59.4, 90.0, 28.8 | 59.9, 89.7, 29.0 |
| Blocks matching by CRC32 | 200 of 200 | 200 of 200 | 200 of 200 |
| Echo throughput each way (kB/s) | 19.17 | 20.17 | 20.11 |
| Connect to notifications on (s) | 1.154 | 1.243 | 1.220 |

Image (`logs/size.txt`): `text` 711.9 kB, `data` 6.4 kB, `bss` 239.0 kB. Boot to the Bluetooth identity line: 3.74 s by the console uptime stamp (`logs/console-boot-ok.txt` line 31), which includes loading the radio firmware.

Written before the first flash (`EXPECTATION.txt`): 330 to 420 kB of flash, 20 to 40 kB/s, 30 to 45 ms median round trip. Result: 718.3 kB, 19.17 to 20.17 kB/s, 59.4 to 59.9 ms. The round trip is suspected to be set by the 15 ms interval (a write waits for one connection event, the echo for the next); not isolated. The flash size is suspected to come from the Wi-Fi driver the Bluetooth controller driver brings along; not isolated.

## What the console shows

Every byte the central writes is also queued to the console. At 115200 baud the console carries about 11.5 kB/s, so a 20 kB/s stream is partly dropped from the console and never from the echo. Run 1 printed 115.4 kB and dropped 83.3 kB of 202.0 kB received; `echo_drop=0` in all 3 runs (`logs/console-run*-nus-lines.txt`).

## Wi-Fi

No Wi-Fi traffic was started. The Bluetooth controller driver selects the Wi-Fi driver, which loads the radio firmware at start-up (console: `FW 1.7, api: 0, build: 298`). The supplicant is not built (`logs/config-proof.txt`), and `app/src/main.c` and `app/prj.conf` hold no scan, join or socket call.

## What broke

- First boot: the console stopped after `received ROM init complete.....` and `main()` never ran (`logs/console-boot-radio-stall.txt`). Suspected cause: the default device tree describes flash partitions for a smaller layout than the 8 MB layout the Toolbox image set writes. Adding `lp_em_cc35x1_8m.overlay` fixed it.
- `osi_filesystem: NVS mount failed: -45` then `fs_nvs: NVS not initialized` (`logs/console-boot-nvs-error.txt`). Suspected cause: bytes an older image left in flash (not dumped). `nvs_prepare` clears it.
- macOS shows the device as "TI CC3xxx" (`logs/run1.txt`) while the advertisement carries `FRL NUS CC35X1`; `nus_test.py` finds it by either name or the service UUID.

## What this does not show

- Not run: a phone or any central other than one Mac with `bleak`.
- Not run: pairing, encryption, range, several connections, or a stream faster than the link can echo.
- Not recorded: the compiler and `bleak` versions; no other flash layout was tried.

## Limits

The `nvs_prepare` erase described under Safety. No pairing or encryption. The console drops bytes it cannot print. One board, one Mac.

## FAQ

Why "TI CC3xxx"? macOS caches the name; match on `FRL NUS CC35X1` or the service UUID. What is `-615`? A Toolbox connect failure; see the [board FAQ](../../cc35x1/FAQ.md).
