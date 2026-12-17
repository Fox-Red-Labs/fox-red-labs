# ZMK keyboard firmware on the LP-EM-CC2340R5: it builds and advertises, pairing is not finished

**Status: partial. ZMK v0.3.0 builds for the LP-EM-CC2340R5 on TI's Zephyr fork, boots in 36 kB of RAM and shows up on a Mac as a Bluetooth LE keyboard, but no key report was seen arrive.** The image is 196.9 kB of flash and 35.6 kB of the 36 kB of RAM (416 bytes free). In 3 of 3 runs the Mac found it 0.16 to 0.76 s into a scan, a link came up in 112 to 345 ms, and the Battery level (100) and Device Information (manufacturer "ZMK Project", model "FRL ZMK") read correctly. macOS then logged `LE HID connection complete` and asked to pair, and nobody clicked the box, so the typed test string was never received.

| Measured, 3 runs | Result | Log |
|---|---|---|
| Flash / RAM used | 196.9 kB (38.5 percent) / 35.6 kB (98.87 percent) | |
| First packet after scan start | 0.76, 0.75, 0.16 s (board already running) | `logs/run1.txt` to `run3.txt` |
| Link up (connect request to connection complete) | 112, 118, 345 ms | `logs/run1-macos.txt` to `run3-macos.txt` |
| GATT reads (Battery, 3 Device Information values) | `GATT: 4 reads ok`, 3 of 3 | `logs/run1.txt` to `run3.txt` |
| Pairing | request seen 3 of 3, `Pairing failed ... error 4827` after 30 s | `logs/run1-macos.txt` |

Words used: 1 kB = 1,024 bytes. **HID** is the Bluetooth keyboard profile (service 0x1812). **Just Works** pairing needs only a click, no passkey. **CCFG** is the chip's boot configuration. **LTO** is link-time optimization; a library built with one compiler version may not link with another. **Kconfig** and **devicetree** are Zephyr's build settings and hardware description. **GATT** is in [docs/vocab.md](../../docs/vocab.md). `west` is Zephyr's build tool, `bleak` a Python Bluetooth library.

## Warning: the flash step erases the chip

The flash command in step 3 uses `-e`, which erases the whole chip, and it writes a new boot configuration (CCFG). The program on the board and its saved settings are lost. Step 1 reads both areas first. To get the earlier firmware back, restore that backup as the board FAQ describes ([How do you put TI's own Bluetooth demo back on the board?](../../cc2340r5/FAQ.md), and the Restore step of [`cc2340r5/AGENTS.md`](../../cc2340r5/AGENTS.md)). A bench check before flashing flagged the configuration write (`logs/preflight.txt`).

## Steps

Needs the fork's `west` workspace ([`cc2340r5/zephyr-ti/README.md`](../../cc2340r5/zephyr-ti/README.md), steps 1 to 4), GCC 12.2 from Zephyr SDK 0.16.8, UniFlash 9.6.0, an XDS110 probe on the board, and for step 4 `bleak` and `pyserial`.

1. Back up the chip. Check the files are 512 kB and 2 kB:

   ```bash
   DSLITE=<uniflash folder>/deskdb/content/TICloudAgent/osx/ccs_base/DebugServer/bin/DSLite; CCXML=cc2340r5/CC2340R5.ccxml; BK=<backup folder>
   $DSLITE memory -c $CCXML -r 0x0,0x20000 -o $BK/main_flash.bin
   $DSLITE memory -c $CCXML -r 0x4E020000,0x200 -o $BK/ccfg.bin
   ```

2. Build. In `SCRATCH`, clone ZMK (`git clone --depth 1 --branch v0.3.0 https://github.com/zmkfirmware/zmk.git`), apply [`zmk-device-is-ready.patch`](zmk-device-is-ready.patch), put the fork's pinned `lvgl` commit (`2b498e6f`) next to it, and make the Python 3.12 venv listed at the top of [`build.sh`](build.sh). Then:

   ```bash
   SCRATCH=<folder> TI_WS=<fork workspace> TC=<GCC 12.2 bin folder> ports/zmk-cc2340r5/build.sh
   ```

   You should see `west build ended with an error (expected at the objcopy step); checking for the ELF`, then a size line `text 182648 data 21038 bss 33343`, and `out/zmk_cc2340r5.hex`.

3. Flash with `-e` (see the warning above), without `-v`:

   ```bash
   <uniflash folder>/dslite.sh --mode flash -c cc2340r5/CC2340R5.ccxml -e -f -u ports/zmk-cc2340r5/out/zmk_cc2340r5.hex
   ```

   You should see `Success` at the end (`logs/flash.txt`).

4. Find the board's address in a Bluetooth scan for "FRL ZMK" and run `host/run3.sh <board address>`. You should see `GATT: 4 reads ok` in each of the three `logs/run*.txt` files and `1 pairing request` per run.

## What the port is

| File | What it does |
|---|---|
| [`board/lp_em_cc2340r5.overlay`](board/lp_em_cc2340r5.overlay) | Hardware layer: direct-GPIO key scanner for BTN-1 (DIO10) and BTN-2 (DIO9), a mock scanner that presses a third key every 6 s (set by the file, not observed), a 1 by 3 key matrix |
| [`board/lp_em_cc2340r5.keymap`](board/lp_em_cc2340r5.keymap) | Key 0 `A`, key 1 `B`, key 2 (the timer-driven one) a macro that types `frl zmk ok` |
| [`board/lp_em_cc2340r5.conf`](board/lp_em_cc2340r5.conf) | Name "FRL ZMK", BLE on, USB and sleep off, a 1 kB C library heap (the fork needs one, [board FAQ](../../cc2340r5/FAQ.md)), size trims |
| [`board/kconfig-shim/`](https://github.com/Fox-Red-Labs/fox-red-labs/tree/main/ports/zmk-cc2340r5/board/kconfig-shim) | A module that declares `WS2812_STRIP` (see the FAQ below) |
| [`zmk-device-is-ready.patch`](zmk-device-is-ready.patch) | The only change to ZMK source: `z_device_is_ready` becomes `device_is_ready` (two lines in `app/src/behavior.c`) |
| [`build.sh`](build.sh), [`host/`](https://github.com/Fox-Red-Labs/fox-red-labs/tree/main/ports/zmk-cc2340r5/host) | Build script; `bleak` scan and GATT checks (`run3.sh` runs three and saves the Mac's Bluetooth log lines) |
| CCFG check | `host/check_ccfg.py` checks the CCFG checksums (`logs/ccfg-check.txt`): three match, the user record's is 0, as in other fork images |

Size trims that make it link: Bluetooth buffers of 68 to 69 bytes and 3 to 4 of them, one connection, report queues of 2 to 6, work-queue stack 1.5 kB, Bluetooth thread stack 640 B ([`board/lp_em_cc2340r5.conf`](board/lp_em_cc2340r5.conf)). With ZMK's own sizes the link fails with RAM over by 7.3 kB (`logs/size.txt`). The board has no storage partition, so settings are off and bonds are not kept across a reset.

## What this does not show

- Whether pairing completes. Expected to fail at the fork's unanswered controller command 0x2025 ([`EXPECTATION.txt`](EXPECTATION.txt)); the step was not reached, so this is unknown. To finish it, click Connect on the macOS pairing box for "FRL ZMK" within 30 s of a connection, then run `host/run3.sh <board address>` again and record the typed string.
- The typed string `frl zmk ok`, key report latency, and the physical buttons: not run.
- The HID report map bytes: macOS reads the map and logs the vendor and product ids (`VID:0x1D50/PID:0x615E`, `logs/run1-macos.txt`) but hides service 0x1812 from apps; the GATT list in `logs/run1.txt` has no 0x1812.
- Scan times include whatever the Mac's scanner was doing; they are not boot times. `bleak` returned after 31.7 to 31.95 s because macOS held the connection for 30 s waiting for the pairing click; the link itself was up in about 0.1 s.
- Restoring the board: the Zigbee firmware that was on the board before was restored after the runs. The read-back matched the backup except sector 0x7F000, where the restored program writes its own settings at start, and the CCFG checksum matched (`logs/restore.txt`). Its console showed `ZB_BDB_SIGNAL_DEVICE_FIRST_START, status: -1` and no join line in the 14 lines saved (`logs/restore-console2.txt`), so a Zigbee rejoin was not confirmed.
- Runs only on TI's Zephyr fork 3.7.0 with ZMK v0.3.0, not on upstream Zephyr or ZMK's main branch. Upstream Zephyr has the board but no Bluetooth controller for it ([board FAQ](../../cc2340r5/FAQ.md)).

## FAQ

Build output was not saved for these errors; causes come from the files named. Tags: [board FAQ](../../cc2340r5/FAQ.md).

- **Kconfig stops on `WS2812_STRIP`.** ZMK v0.3.0's `sofle` shield declares `WS2812_STRIP`, which Zephyr 3.7 renamed to `WS2812_STRIP_SPI`, and Kconfig turns the warning into an error. Add [`board/kconfig-shim/`](https://github.com/Fox-Red-Labs/fox-red-labs/tree/main/ports/zmk-cc2340r5/board/kconfig-shim) as a module. Tag: Third-party behavior.
- **Kconfig cannot find LVGL symbols.** ZMK's display Kconfig names them; add the `lvgl` module at the fork's pinned commit (`build.sh`). Tag: Third-party behavior.
- **`z_device_is_ready` is missing.** Zephyr 3.7 removed it; apply [`zmk-device-is-ready.patch`](zmk-device-is-ready.patch). Tag: Third-party behavior.
- **The link fails on LTO with GCC 14.3.** TI's `ecc.a` is LTO bytecode from GCC 12; use GCC 12.2 from Zephyr SDK 0.16.8 (`build.sh` header). Tag: Tool or docs.
- **RAM overflows by 7.3 kB.** Use the trims above. Tag: Chip limit.
- **The fork's last build step fails at an empty `objcopy` path.** `build.sh` writes the hex itself. Tag: Tool or docs ([board FAQ](../../cc2340r5/FAQ.md)).
- **macOS shows a pairing box and `bleak` connects only after about 32 s; the log says `Pairing failed to device ... with error 4827`.** macOS asks for Just Works pairing when it sees the HID service and gives up after 30 s without a click. Click Connect on the box. Tag: Unknown (suspected: Setup or handling).

## Source and license

ZMK v0.3.0 (commit `edf5c0814fd3`, `logs/tool-versions.txt`) is MIT, copyright The ZMK Contributors ([`third-party/zmk/LICENSE`](../../third-party/zmk/LICENSE)). This folder holds no ZMK source: the patch is a two-line change to it, and the board files are original. `third-party/zmk/` is a record only; `build.sh` clones v0.3.0 itself. A product that ships this code ships MIT-licensed ZMK code, and its maker reads that license. The build also uses TI's Zephyr fork and its `lvgl` checkout; their licenses were not checked here.

Built and run 2026-12-14 on an arm64 Mac, Darwin 25.5.0, with TI's `simplelink-zephyr` `v3.7.0-ti-1.00.01_ga`, GCC 12.2 from Zephyr SDK 0.16.8, and UniFlash 9.6.0.5764 (`logs/tool-versions.txt` was read after the runs). One LP-EM-CC2340R5.
