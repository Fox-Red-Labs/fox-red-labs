# Does the TI fork of Zephyr run hello_world and the Bluetooth peripheral sample on the LP-EM-CC2755P10?

Yes. Both samples, built from the TI fork of Zephyr (https://github.com/TexasInstruments/simplelink-zephyr) for the board `lp_em_cc2755p10`, were flashed and seen running. hello_world printed its two banner lines after each of 3 resets. The unchanged `samples/bluetooth/peripheral` advertised as "Zephyr Peripheral Sample Long" and a Mac heard it in 3 of 3 scans. Status: Works. Nothing was connected to the Bluetooth side.

| | hello_world | Bluetooth peripheral |
|---|---|---|
| Flash used | 33.8 kB | 233.7 kB |
| RAM used | 8.3 kB of 162 kB | 53.1 kB of 162 kB |
| On the board | banner after 3 of 3 resets | 103 to 114 advertising events heard in 60 s, 3 of 3 scans, median -54 dBm |

Terms: [vocab](../../docs/vocab.md), [FAQ.md](FAQ.md), [LP-EM-CC2755P10 FAQ](../../cc2755p10/FAQ.md). 1 kB = 1,024 bytes. **CCFG** and **SCFG** are the chip's two boot configuration areas (2 kB and 1 kB). **west** is Zephyr's build command. **DSLite** is UniFlash's command-line programmer. **LTO** is the compiler's link-time optimization, whose bytecode a library can carry. **HSM area** is the top 96 kB of flash (0xE8000 up), which the debugger cannot read or write ([cc2755p10/AGENTS.md](../../cc2755p10/AGENTS.md)). **HCI** is the interface between the Bluetooth host and the controller. Checked 2026-12-13 on an Intel Mac, macOS 15.7, one LP-EM-CC2755P10 on a standalone LP-XDS110 debug probe.

Contents: [what the flash step writes](#what-the-flash-step-writes), [the board](#the-board), [steps](#steps), [what was measured](#what-was-measured), [what broke](#what-broke-and-what-was-found), [limits](#limits).

## What the flash step writes

The load that puts the image on the board is a DSLite flash with `-e -f -u`. It erases main flash, CCFG and SCFG first, then writes all three from a `.hex` file (`logs/backup.txt` says the erase clears the CCFG and SCFG; `logs/restore.txt` calls it a chip erase and load, but the command is DSLite's default erase, not its Chip Erase setting, which `cc2755p10/AGENTS.md` says never to use on this chip; `restore.sh` has the command). In the flash log the hello_world load wrote 33.8 kB of main flash, then 2 kB at 0x4e020000 (CCFG) and 1 kB at 0x4e040000 (SCFG) (`logs/flash-hello-try1.log`). A load that stops between the erase and the write would leave the board without a CCFG and SCFG; that case was not logged.

The image the build makes carries its own CCFG and SCFG, and they are not the board's. `host/segment_check.py` found 133 CCFG bytes and 84 SCFG bytes that differ (`logs/segment-hello.txt`, `logs/segment-peripheral.txt`). The `.hex` that was flashed therefore holds main flash from the image and the board's own CCFG and SCFG bytes from the backup (`host/make_hex.py`). The image's own CCFG and SCFG were never written.

Because every load rewrites those sectors, the steps start with a backup and end with a restore that is read back and compared. In the logged run the restore wrote main flash 0 to 0xE8000, CCFG and SCFG back; `logs/restore.txt` calls it a "DSLite chip erase and load" and does not show the command. This folder's `restore.sh` runs DSLite with `-e -f -u`. CCFG and SCFG read back with the same SHA-256 as the backup (`MATCH` for both). Main flash read back equal except 108 bytes between 0xE71D4 and 0xE723F, all in sector 0xE7000 to 0xE7FFF. Suspected cause: the restored program wrote its settings after it started; `logs/restore.txt` says so, but nothing logged the writer, so it was not identified. The HSM area is not touched.

## The board

| Part | Fact | Source |
|---|---|---|
| Chip | CC2755P10, Arm Cortex-M33 at 96 MHz, 1 MB flash, 162 kB RAM | `logs/fork-facts.txt` (board file `lp_em_cc2755p10.dts`, `clock-frequency = <96000000>`), `logs/sizes.txt` |
| Zephyr board | `lp_em_cc2755p10`, qualifier `cc2755p10`, in `boards/ti/` of the fork; it declares a `ti,bt-hci` node | `logs/build-extracts.txt`, `logs/fork-facts.txt` |
| Debugging in Zephyr | The fork's board page says there is no debug support in Zephyr for this board; flash with UniFlash or Code Composer Studio | `logs/fork-facts.txt` |
| Console | `zephyr,console = &uart0`, the probe's application UART at 115200 baud | `logs/fork-facts.txt`, `logs/hello-run1.txt` |
| Flash path used | DSLite load of a `.hex`: main flash from the image, CCFG and SCFG from the backup; no `west flash` | `logs/flash-hello-try1.log` |

## Steps

You need the board, its probe, [UniFlash 9.6.0](https://www.ti.com/tool/UNIFLASH) (its `dslite.sh` is the DSLite used here: `DSLite version 21.0.0.4106` in `logs/flash-hello-try1.log`), and a DSLite target file (`.ccxml`) for the LP-EM-CC2755P10 on your probe, made in Code Composer Studio. Use its absolute path. Set `DSLITE` to the path of `dslite.sh` and `CCXML` to that file. Plan for about 24 minutes per build, almost all of it waiting (`logs/build-extracts.txt`).

1. **Toolchain (terminal, once).** Download the Zephyr SDK 0.16.8 minimal archive and its `arm-zephyr-eabi` toolchain archive from https://github.com/zephyrproject-rtos/sdk-ng/releases/tag/v0.16.8 (`zephyr-sdk-0.16.8_macos-x86_64_minimal.tar.xz` and `toolchain_macos-x86_64_arm-zephyr-eabi.tar.xz` for an Intel Mac; the `aarch64` pair is for Apple Silicon and was not tried). Unpack the first, then unpack the second inside the first's folder. The build prints `-- Found toolchain: zephyr 0.16.8` and `The C compiler identification is GNU 12.2.0`.
2. **The TI checksum tool (terminal, once).** In a Python 3.12 virtual environment run `pip install --only-binary=:all: lief` and `pip install --no-deps ti-simplelink-crc-tool`; the versions installed were not saved. `crc_tool` must be on the PATH of the build. The build log also shows west 1.5.0, CMake 4.4.4 (in the same virtual environment), Ninja and dtc 1.8.1 (`/usr/local/bin/dtc`); how they were installed was not saved.
3. **Workspace (terminal).** `west init -m https://github.com/TexasInstruments/simplelink-zephyr --mr v3.7.0-ti-1.00.01_ga <zephyr workspace>`, then `west update` in it. The build prints `Zephyr version: 3.7.0` and `build: cbababd4c1b4` (the tag's commit, https://github.com/TexasInstruments/simplelink-zephyr/commit/cbababd4c1b4a1f1a844eb05ab798c0974518cb6).
4. **Build (terminal, about 24 min each).**
   ```
   export ZEPHYR_TOOLCHAIN_VARIANT=zephyr ZEPHYR_SDK_INSTALL_DIR=<SDK 0.16.8 folder>
   west build -p always -b lp_em_cc2755p10 zephyr/samples/hello_world -d <build output>/hello_world
   west build -p always -b lp_em_cc2755p10 zephyr/samples/bluetooth/peripheral -d <build output>/peripheral
   ```
   You should see `FLASH: 34592 B` for hello_world and `FLASH: 239272 B` for the peripheral sample in the linker's memory table (`logs/build-extracts.txt`). The build does not touch the board.
5. **Back up the board.** `ports/zephyr-cc27xx/backup.sh <backup folder>`. It reads main flash 0 to 0xE8000, CCFG and SCFG twice each with DSLite and stops if two reads differ. You should see three `read twice, identical` lines and `OK: backed up`; the logged backup read 928 kB of main flash, 2 kB of CCFG and 1 kB of SCFG (`logs/backup.txt`; the exact byte counts are in it). Keep this folder: it holds the board's own configuration.
6. **Check the image.** `python3 ports/zephyr-cc27xx/host/segment_check.py <build output>/hello_world/zephyr/zephyr.elf <backup folder>`. It prints the segments and every CCFG and SCFG byte range that differs, and exits 1 on any difference. You should see `RESULT: configuration DIFFERS from the board's` with 133 CCFG and 84 SCFG bytes (`logs/segment-hello.txt`).
7. **Make the file and flash.** `python3 ports/zephyr-cc27xx/host/make_hex.py <build output>/hello_world/zephyr/zephyr.elf <backup folder> hello.hex`, then `ports/zephyr-cc27xx/flash.sh hello.hex hello-flash`. You should see `flashed on try 1`, and the DSLite log ends in `Success` (`logs/flash-hello-try1.log`).
8. **Watch.** `python3 ports/zephyr-cc27xx/host/serial_capture.py --port /dev/cu.usbmodem<probe serial>1 --seconds 8 --reset-cmd "<UniFlash folder>/simplelink/imagecreator/bin/xds110reset -a toggle -d 100 -s <probe serial>"` (needs `pyserial`). The port is the probe's application UART; the script holds it open, resets the chip and prints the lines. You should see `*** Booting Zephyr OS build cbababd4c1b4 ***` and `Hello World! lp_em_cc2755p10/cc2755p10` (`logs/hello-run2.txt`). For the peripheral sample, flash its `.hex` the same way, then `python3 ports/zephyr-cc27xx/host/ble_scan.py --seconds 60` (needs `bleak` and `pyobjc-framework-CoreBluetooth`); the last lines give the event count and the signal level (`logs/ble-run1.txt`).
9. **Put the board back.** `ports/zephyr-cc27xx/restore.sh <backup folder>`. It writes a `.hex` from the backup, loads it, reads main flash, CCFG and SCFG back and prints how many bytes differ. You should see CCFG and SCFG `read back equal to the backup`; main flash may differ in one sector (36 bytes in the logged run; suspected cause: the program wrote its settings, writer not identified). Steps 5 to 9 ran on the board with these scripts (`logs/reader-steps-check.txt`); steps 1 to 4 were not re-run for this check; the backup and restore in `logs/backup.txt` and `logs/restore.txt` were made with other tooling.

If a load fails, `flash.sh` and `restore.sh` print the last lines of the DSLite log. After a failed restore, repeat it until it passes before you use the board for anything else.

## What was measured

Method for every row: one build per sample; sizes from the linker's memory lines; runs on the board flashed through DSLite as above; serial read from the application UART after a reset from the probe; Bluetooth seen by a Mac scan with the allow-duplicates option, 60 s, callbacks within 20 ms counted as one event, no connection.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| hello_world flash | 33.8 kB | linker FLASH used, GCC 12.2.0 | measured | `logs/sizes.txt` |
| hello_world RAM | 8.3 kB of 162 kB | linker RAM used | measured | `logs/sizes.txt` |
| peripheral flash | 233.7 kB | sample unchanged, linker FLASH used | measured | `logs/sizes.txt` |
| peripheral RAM | 53.1 kB of 162 kB | linker RAM used | measured | `logs/sizes.txt` |
| hello_world banner | 3 of 3 resets | both lines each time; run 1 had 3 stray characters first | measured | `logs/hello-run1.txt` to `hello-run3.txt` |
| Peripheral serial start | 3 of 3 resets | `Bluetooth initialized` and `Advertising successfully started`, plus 3 error lines each time | measured | `logs/periph-serial-1.txt` to `periph-serial-3.txt` |
| Advertising events heard | 108, 103, 114 in 60 s | Mac scan, 3 runs | measured | `logs/ble-run1.txt` to `ble-run3.txt` |
| Signal level | min -63, median -54, max -52 dBm | each of the 3 runs; the Mac was on the same bench | measured | `logs/ble-run1.txt` to `ble-run3.txt` |
| CCFG bytes the image would change | 133 of 2,048 (1 body byte, 4 checksum bytes, 128 user-record bytes) | image against the board's own | measured | `logs/segment-hello.txt` |
| SCFG bytes the image would change | 84 of 1,024 (80 body bytes, 4 checksum bytes) | same | measured | `logs/segment-hello.txt` |
| Flash tries | 1 each | DSLite load of the `.hex`; one log per image, named try1 | measured | `logs/flash-hello-try1.log`, `logs/flash-peripheral-try1.log` |
| Restore | main flash 108 bytes differ, CCFG and SCFG equal | all 108 in sector 0xE7000; writer not identified | measured | `logs/restore.txt` |
| Restore with this folder's scripts | main flash 36 bytes differ, CCFG and SCFG equal | steps 5 to 9 run once with the hello_world image; all 36 in sector 0xE7000; writer not identified | measured | `logs/reader-steps-check.txt` |
| Build wall time | 24 min 13.6 s (hello_world), 24 min 13.5 s (peripheral) | user CPU time 23.2 s and 36.7 s | measured | `logs/build-extracts.txt` |

Rows for `data/results/cc2755p10.csv` are in `RESULTS-ROWS.csv`. The ids `zephyr_banner_runs`, `zephyr_ble_adv_seen` and `zephyr_ble_rssi_dbm` are new.

## What broke and what was found

1. **GCC 14.3 cannot link the prebuilt `ecc.a`.** A cross toolchain with GCC 14.3.0 stopped with `lto1: fatal error: bytecode stream in file '<zephyr workspace>/modules/hal/ti/simplelink_lpf3/source/third_party/ecc/lib/gcc/m33f/ecc.a' generated with LTO version 12.0 instead of the expected 14.0` (`logs/build-extracts.txt`). Zephyr SDK 0.16.8 (GCC 12.2.0) links. Suspected cause: the library, which the fork's hal module ships prebuilt, was built with GCC 12.
2. **`crc_tool: command not found`** after a good link (`logs/build-extracts.txt`). The TI checksum tool is a separate pip package; installing it as in step 2 fixed it.
3. **`/arm-zephyr-eabi/bin/arm-zephyr-eabi-objcopy: No such file or directory`** and `Could not find a package configuration file provided by "Zephyr-sdk"` when `-DZEPHYR_SDK_INSTALL_DIR=<build root>/tc12`, a folder with only a toolchain, was given (`logs/build-extracts.txt`). Suspected for the first: the path starts at `/arm-zephyr-eabi`, so the variable that should hold the SDK folder was empty. An SDK folder (the minimal archive plus the toolchain) built without either error (`build-hello-ok.log` in the extracts).
4. **The CCFG and SCFG differ.** The image's configuration areas are not the board's (see What the flash step writes), so the flash file uses the board's own. Whether the image's values (CCFG byte 0x03F is 0x00 against the board's 0xFC, `logs/segment-hello.txt`) would open or close anything was not worked out.
5. **The peripheral sample prints three error lines at every start** (`logs/periph-serial-1.txt`) and still advertises. Cause not found.
6. **The name is cut.** The sample's configured name has 34 characters (`EXPECTATION.txt`); the Mac saw the first 29 (`logs/ble-run1.txt`). Suspected: the 31-byte scan-response limit.
7. **A build takes about 24 minutes of wall time for 23 to 37 s of CPU time** (`logs/build-extracts.txt`). Cause not found.
8. **TI marks this repository deprecated** in its README: it was merged into https://github.com/TexasInstruments/zephyr at Zephyr v4.4.0 (`logs/fork-facts.txt`). Not tried here (FAQ).

## If you see this

- `generated with LTO version 12.0 instead of the expected 14.0`: build with Zephyr SDK 0.16.8 (FAQ).
- `crc_tool: command not found`: install `ti-simplelink-crc-tool` (FAQ).
- `Unable to send 0x2025 to driver (err -2)` at start-up of the Bluetooth sample: advertising still starts (FAQ).

More in [FAQ.md](FAQ.md).

## Where these facts come from

Tools: west 1.5.0, CMake 4.4.4, Zephyr SDK 0.16.8 (GCC 12.2.0, binutils 2.38), dtc 1.8.1, Python 3.12.13, UniFlash 9.6.0 (DSLite 21.0.0.4106), checked 2026-12-13; `ti-simplelink-crc-tool`, `lief`, `bleak` and `pyserial` were installed with pip and their versions were not saved. Fork: https://github.com/TexasInstruments/simplelink-zephyr at v3.7.0-ti-1.00.01_ga (`logs/fork-facts.txt`). Logs in `logs/`, expectation and addendum in `EXPECTATION.txt`, rows in `RESULTS-ROWS.csv`, assistant notes in `AGENTS.md`, board notes in `cc2755p10/AGENTS.md` and `cc2755p10/FAQ.md`. Earlier work on this board with the same fork: `ports/cc1407p-zephyr/README.md`.

## Limits

Not tried: the connectable side (no phone connected, no pairing, no read of the services), a Bluetooth sample on any other fork or on upstream Zephyr, power measurements, a run longer than a few minutes, the fork's merged successor. The advertising interval was not measured on the board. Main flash does not read back byte for byte after a restore (see What the flash step writes).

Next: build the sample you want through step 4, then follow steps 5 to 9 before and after any load.
