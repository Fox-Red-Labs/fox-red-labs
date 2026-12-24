# Zephyr on the CC1354P10: SoC wrapper, board files, `hello` and the S1G radio core

An out-of-tree Zephyr v4.5.0 module for the CC1354P10 on the LP-EM-CC1354P10-1 kit. It holds two pieces of a larger Zephyr port that is offered in pieces:

- the SoC wrapper and board files, with `hello`, an application that prints a banner on the console UART and toggles the LED;
- the S1G (sub-1 GHz) radio's PHY core, with `radio_ping`, a shell that sends and receives raw 802.15.4g frames between two kits.

There is no 802.15.4 MAC and no Thread in this folder. Later pieces would add Zephyr's 802.15.4 driver for this radio and OpenThread on top of it, then a 2.4 GHz driver, joining, and the peripheral drivers.

As of Zephyr v4.5.0 there is no merged support for the CC13x4 family. The chip and board files come from Zephyr pull request #116784 (open when this was written), kept unchanged in this repository under `third-party/zephyr-pr-116784/`; this folder wraps them so they can be used from outside the Zephyr tree. It is a contributor's report from the author's own kits: the author started both applications only after a pin reset, and the images never carry the chip's customer configuration (CCFG). Read Known limitations first.

## Known limitations

**Lab check (2026-12-22).** The lab built `hello` with these scripts, got the same `zephyr.hex`, and wrote it to an LP-CC1354P10-1 whose CCFG selects the low-frequency crystal. It started after 3 of 3 pin resets and after one cold power-up (USB unplugged for about 15 seconds; seen by the green LED blinking).

**Lab check (2026-12-23).** The lab built `hello` and `radio_ping` from a new input folder made by `fetch-inputs.sh`, in a `debian:trixie` amd64 container, and got the hashes and sizes in the table below. The lab has not run `radio_ping` on a board: the radio counts on this page are the contributor's.

- **`radio_ping` has not been started from a cold power-up.** The author's bench has no way to cut a kit's power. `hello` was, once, on the lab's kit (note above); a comment in the pull request's `ccfg.c` reports a hang at cold power-up on a chip whose CCFG selects the low-frequency crystal, and that kit's does.
- **The radio was run between two kits a few centimetres apart, without antennas, at 10 dBm.** Range, antennas and other power settings were not tried.
- `radio tx` and `radio txn` send at once: they do not listen first, and nothing is acknowledged or sent again. The PHY core has no limits per channel. Keeping within the rules of the band where it is used is up to the user. `radio cw` stays on until it is switched off.
- `radio_ping` does not call all of the PHY core. Sending at a set time, receiving in a time window, carrier sense as part of a send, the 64-bit radio clock and closing the radio are there for the driver of the next piece. They are compiled here and were not run for this piece.
- The antenna switch pins (DIO34, DIO35, DIO3) come from TI's SysConfig data for this board. They were not measured. At this distance the signal levels under Results fit a switched-in S1G path but do not prove it.
- The radio settings are older than the code they run with. They were generated with Radio Config 1.18.0 (TI's SDK 7.40.00.77); the RF core patch and driverlib used in the build are from SDK 8.30.01.01, and the RF driver is from the `hal_ti` commit the fetch script names. The runs under Results used this mix. Settings from the newer Radio Config 1.20, which comes with SDK 8.30.01.01, were not tried with this PHY core. In the files compared, they differ for this PHY only in values of the power table, the one for 10 dBm included.
- One board, one kit design.
- None of the three patch files for the pull request's `power.c` has been sent to the pull request, which has been force-pushed since the commit used here. Its head on 2026-12-22 (`b67cb6672bf3`) was read, not built: `power.c` is the same file there, so the patches apply to it as they are.

## Files

| File | What it is |
|---|---|
| `app/hello/` | Banner on the console, LED toggle. Shows that the SoC files, device files, patches and board files build and boot |
| `app/radio_ping/` | Shell commands on the PHY core: tune, send, receive, count, signal strength, carrier sense, test carrier. The list is at the top of `src/main.c` |
| `drivers/ieee802154/subg_phy_cc13x4.c`, `.h` | The S1G PHY core: 500 kbps 2-GFSK 802.15.4g frames on 25 channels, 903 to 927 MHz, through TI's RF driver. It uses nothing from Zephyr. Its comments name the functions of `cc1354p10/subghz/ot-ti-subg/radio_subg.c` that the code comes from |
| `drivers/ieee802154/board_antenna_lp_em_cc1354p10_1.c` | The RF driver's settings for this kit and its antenna switch |
| `drivers/ieee802154/syscfg/` | Radio settings that TI's SysConfig tool generated, unedited, with a `SOURCE` note and their licence |
| `Kconfig`, `drivers/CMakeLists.txt` | The option `CONFIG_SUBG_PHY_CC13X4` and what it builds |
| `soc/ti/cc13x4_cc26x4/` | SoC wrapper: Kconfig files, CMake, `soc.yml` and two headers that let the pull request's SoC files be used from outside the Zephyr tree |
| `boards/ti/lp_em_cc1354p10_1/` | `_bench.conf`, `_bench.overlay`: Kconfig and devicetree settings merged into every build for this board (GPIO, serial console) |
| `dts/arm/ti/cc13x4_cc26x4_periph_base.dtsi`, `dts/bindings/` | Devicetree nodes the pull request's files leave out (pin control, the first GPIO port, UART0) and one binding |
| `hal/CMakeLists.txt`, `hal/subg_clockp_zephyr.c` | Builds TI's driverlib, Power driver and OS layer for this chip; a clock layer that fits the room TI's drivers reserve for it |
| `CMakeLists.txt`, `zephyr/module.yml` | The Zephyr module that holds the above |
| `patches/` | Three small patches to `power.c` of the pull request (the third gives the Power driver its calibration function when the PHY core is on; without it the driver calls an empty pointer, and opening the radio faulted); each says at its top what it changes and why. `build.sh` applies them to a copy, never to the files under `third-party/` |
| `build.sh`, `tools/make-hal-overlay.sh`, `tools/fetch-inputs.sh` | The build script (its header lists the options and folders), a helper that lays out TI's device files for it, and a script that fetches the build inputs into a new folder |
| `third-party/zephyr-pr-116784/` at the top of this repository, not in this folder | Not this folder's own work: 22 files of the pull request, unchanged, with the Apache-2.0 text and a `SOURCE.md` that says what they are and lists the first 12 characters of each file's git blob id |
| `RESULTS-ROWS.csv` | The measured rows, in the columns of `data/README.md` |
| `LICENSE` | The Apache-2.0 text |

## What it needs

None of these is in this folder.

| Input | Revision used | Where `build.sh` looks for it |
|---|---|---|
| Zephyr | v4.5.0 | `$SUBG_ZEPHYR_TI/zephyr` |
| Zephyr SDK | 1.0.1 (its `arm-zephyr-eabi` toolchain and its `dtc`) | `$SUBG_ZEPHYR_TI/zephyr-sdk-1.0.1` |
| Python with the packages the build uses (west, pyelftools, PyYAML, pykwalify, jsonschema, packaging, anytree, intelhex) | a virtual environment; the versions are listed in `tools/fetch-inputs.sh` | `$SUBG_ZEPHYR_TI/py` |
| Zephyr modules `hal/cmsis_6`, `hal/cmsis`, `lib/picolibc` | as Zephyr v4.5.0's `west.yml` names them | `$SUBG_ZEPHYR_TI/modules/` |
| The pull request's SoC and board files | commit `846c959063bf`, kept unchanged here (22 of the 27 files the pull request changes; `SOURCE.md` names the five left out) | `third-party/zephyr-pr-116784/files` at the top of this repository, two levels up from this folder; `TI_PR_116784_SRC` names another copy |
| CC13x4/CC26x4 device files (driverlib sources, register headers, RF patches, start-up files, CMSIS header, ROM files) | TI's SimpleLink CC13xx/CC26xx SDK 8.30.01.01: `TexasInstruments/cc13xx_cc26xx_sdk` at tag `lpf2-8.30.01.01` (commit `5b31d0a49033`) | `$CC13X4_HAL`, default `$SUBG_ZEPHYR_TI/hal-cc13x4`; `tools/make-hal-overlay.sh` makes it from an SDK tree named by `SUBG_SIMPLELINK_SDK` |
| TI's Power driver, RF driver and OS layer for Zephyr | `zephyrproject-rtos/hal_ti` at commit `5e2cb42ecb5c` (its `master` on 2026-11-23), folder `simplelink_lpf2`; not the revision Zephyr v4.5.0 pins | `$HAL_TI_LPF2`, default `$HOME/hal_ti/simplelink_lpf2` |
| `cmake`, `ninja` and `patch` | as Zephyr v4.5.0 requires | on the `PATH` that `build.sh` sets (it replaces `PATH`, it does not extend it) |

`SUBG_ZEPHYR_TI` defaults to `$HOME/zephyr-ti`; build folders go under `$SUBG_ZEPHYR_BUILD`, default `$HOME/zephyr-build`. No `west` workspace is used: the script passes the module list to CMake itself. The workspace the results were made with was put together by hand, without `west`.

### Fetching the inputs

`tools/fetch-inputs.sh` fetches everything in the table except `cmake`, `ninja` and `patch` into one new folder. Run it from this folder:

```
SUBG_ZEPHYR_TI=$HOME/zephyr-ti tools/fetch-inputs.sh
export SUBG_ZEPHYR_TI=$HOME/zephyr-ti
export HAL_TI_LPF2=$SUBG_ZEPHYR_TI/hal_ti/simplelink_lpf2
```

It refuses if the folder exists, deletes nothing outside the new folder, needs no root and does not use `west`. When it finishes it prints both `export` lines with the folder's full path. Linux on x86-64 only; the folder's path must have no spaces. It needs `curl`, `git` (2.25 or later), `tar` with `xz`, `sha256sum` and a `python3` that can make a virtual environment (`SUBG_HOST_PYTHON` names another).

It reaches only github.com (and the GitHub hosts that serve archives) and the Python package index. It downloads about 450 MB and the folder ends near 3.3 GB: the Zephyr v4.5.0 source archive, the Zephyr SDK 1.0.1 release files, source archives of seven Zephyr modules (it fetches all the modules the later pieces need, not only the three that `hello` and `radio_ping` use), a second `hal_ti` archive, a partial clone of TI's SDK at the tag above, and the Python packages. What it checks: the Zephyr archive against a sha256 written in the script, the SDK archives against the release's checksum file, the TI SDK checkout's commit id by its first 12 characters, and for `hal_ti` only that the archive's top folder carries the expected commit id. The module and `hal_ti` archives are not checked against a checksum. The Python packages are pinned to the versions the author's build used.

Run history: earlier versions of the script (before the pins and the Zephyr checksum were added) were run four times, the last on 2026-12-21 under WSL with git 2.25.1. The version in this folder was run once, on 2026-12-21, from a copy of this folder, into a new folder, under WSL with git 2.25.1: it finished, the downloaded Zephyr archive passed its checksum (it is byte for byte the archive the author's workspace was made from, downloaded on 2026-12-05), and the installed Python packages were exactly the pinned list. The fetched Zephyr tree, the seven modules, the device files and `hal_ti` equalled the author's hand-made workspace (no file differs), and `hello` built from the fetched folder with this folder's files to the same image as the author's workspace builds: `zephyr.hex` and `zephyr.bin` equal, FLASH 19,872 bytes, RAM 4,856. The Zephyr SDK was not compared. The lab has since used it and built `hello` to the same image (note at the top). `radio_ping` was built from the author's workspace, not from a fetched folder.

Device files: `tools/make-hal-overlay.sh`, run with `SUBG_SIMPLELINK_SDK` set to an SDK 8.30.01.01 tree, copies them and refuses if the target exists. It removes `driverlib/bin` (prebuilt libraries; the build compiles driverlib from source). It copies the SDK's licence text from the top of the SDK tree when that file is there; run from `fetch-inputs.sh` it is not there (that script checks out only the device folder), and each device file carries its own notice.

About the pull request: #116784 was opened from a personal fork; its files carry Texas Instruments' copyright. It is an open pull request, not a TI release. Its branch has been rewritten since the commit used here, and that commit is no longer one of its commits; the files the build reads are therefore kept here, unchanged, and `SOURCE.md` gives the commit, each file's blob id and the five files left out. Using another copy of them: set `TI_PR_116784_SRC` to a folder that holds them with their Zephyr paths.

## Building

```
./build.sh hello --pristine
./build.sh radio_ping --pristine
```

The first argument is a folder under `app/` or the path of any application folder. The image is `$SUBG_ZEPHYR_BUILD/<name>/zephyr/zephyr.hex`; `<name>` is `zephyr-<app>-<board>` unless `--out <name>` gives another. The script's header lists the other options. It builds from the pull request's files in a copy (`$SUBG_ZEPHYR_BUILD/ti-pr-116784-patched`) with the patches applied, runs CMake with that copy as board and devicetree root and this folder as an extra Zephyr module, and merges the board's `_bench` files. With `--pristine` it deletes the build folder `$SUBG_ZEPHYR_BUILD/<name>`, and it remakes the patched copy whenever a file or patch has changed; it deletes nothing else. It needs Linux; it was written and run under WSL.

| Application | FLASH | RAM | `zephyr.hex` sha256 starts |
|---|---|---|---|
| `hello` | 19,872 bytes | 4,856 bytes | `3713a134a4f9` |
| `radio_ping` | 68,296 bytes | 17,024 bytes | `07f8b2906a7e` |

The sizes are as the build reports them. Each application was built twice, in different folders, to the same file; the third patch does not change `hello`. The image holds main flash only, plus a flat `zephyr.bin` beside the hex.

## Flashing, and what an image writes

There is no flash script. Images were written over the kit's XDS110 probe with TI's UniFlash command-line tool (`dslite`). `west flash` was not tried; the pull request's `board.cmake` names a J-Link runner.

**The image leaves the CCFG alone.** It has nothing at 0x50000000, where the CCFG is. A chip it is written to keeps the CCFG it has, the serial bootloader setting included, provided the flash tool erases only what it writes. Use the tool's setting that erases only the sectors being written (in UniFlash "Necessary Sectors Only (Retain untouched content within sector)"). Do not erase the whole chip: that was not tried here and should be expected to clear the CCFG. Before the first write, read the chip's main flash and its CCFG to files and keep them. TI's SDK `startup_files/ccfg.c` says in a comment that the ROM boot loader is called when the CCFG's image-valid field does not hold a valid vector table address, so a chip with a blank CCFG should not be expected to start this image; that was not tried here either.

The write of `hello` was checked on 2026-12-21, on one kit whose CCFG had been written by a FreeRTOS image built with TI's SDK (low-frequency crystal). The file written was `zephyr.hex`, 56,002 bytes, main flash 0x0 to 0x4D9F, from a folder made by an earlier version of the fetch script; it is byte for byte what the author's workspace builds.

| Step | What was seen |
|---|---|
| The CCFG (2 kB at 0x50000000) read twice before the write | the two reads equal |
| Write with `dslite` 9.7.2: `dslite.bat --config=<ccxml> -f -v zephyr.hex`, without `-b Erase` (that option asks for an erase action before loading); erase setting "Necessary Sectors Only (Retain untouched content within sector)" | verification passed |
| The CCFG read back after the write | equal, byte for byte, to the copy from before |
| Start after a pin reset, console on the probe's UART at 115200 | 3 of 3: `*** Booting Zephyr OS build 4.5.0 ***`, then `Hello World! lp_em_cc1354p10_1/cc1354p10` |

The image that had been on the kit was put back afterwards the same way; its CCFG was again equal to the first copy.

`radio_ping` was written to two kits the same way on 2026-12-22. Both had the CCFG of a FreeRTOS image built with TI's SDK. Read back after the runs in the table under Results, it was equal on both to the copy from before the write. For the two further tests described there the same file was written to both kits a second time, after other images had been on them. The CCFG was next read when the kits' earlier images had been put back, and was again equal on both.

The command does not name the erase setting, because it is the tool's default for this chip: UniFlash 9.7.2 lists it as `defaultValue` of `FlashEraseSetting` in its file `CC13x4x10_CC26x4x10_FlashProperties.xml`. The setting in force was not printed during the write. Reading the CCFG back after the first write is the check.

The command needs a target configuration file (`.ccxml`) for the kit and its probe, which UniFlash makes; none is in this folder. With two kits on one computer make one file per kit, each naming its probe's serial number.

## Sending frames between two kits

Write `radio_ping` to two kits and open a console on each, 115200 baud, 8N1, on the probe's UART. Press the reset button: each prints `*** Booting Zephyr OS build 4.5.0 ***` and then `radio_ping: type 'radio open', 'radio ch 8', 'radio rx on'`. Give one command at a time and wait for its answer. On both kits:

```
radio open
radio ch 8
radio quiet on
```

`radio open` answers `open 0`, and `radio ch 8` answers `ch 8 (911000 kHz) rc 0 status 0x0400`. Then, on the receiving kit:

```
radio stats clear
radio rx on
```

on the sending kit (1000 frames of 20 bytes, 10 ms apart):

```
radio txn 1000 20 10
```

and, when that has printed its `txn sent` line, on the receiving kit:

```
radio stats
```

Each frame carries its number. The last line, `test: rx 1000 first 0 last 999 breaks 0`, says that all 1000 came, in order. `breaks` counts the places where a number did not follow the one before. `radio stats clear` prints everything and then sets the last two lines (`app` and `test`) to zero, so give it before each run. The `core` and `phy` lines count from the board's last reset.

## Results

The radio results below come from the default image, which has no CCFG. Earlier results of the author's, from images that carried the CCFG, are not used here.

The rows in `RESULTS-ROWS.csv` are the author's own: the sizes come from the linker, the rest from the serial console. The radio was not repeated on the lab's bench. They are in the lab's results columns but not in `data/results/`. Three test names are not in `data/benchmark-suite.json`: `subg_frames_ok_pct` is this folder's own (numbered raw frames that arrived, in percent of those sent); `boot_alive_pct` and `flash_keeps_ccfg` are used as in `cc1354p10/subghz-ble/`.

`radio_ping`, 2026-12-22, one pass through the list with nothing repeated: two LP-EM-CC1354P10-1 kits a few centimetres apart, without antennas, 10 dBm, frames 10 ms apart. The table gives frames received of frames sent; the sender counted every frame as sent.

| What was run | Kit 1 to kit 2 | Kit 2 to kit 1 |
|---|---|---|
| Channel 8, 20 bytes, 1000 frames, three runs, a pin reset before each | 1000, 1000, 1000 | 1000, 1000, 1000 |
| Channel 8, 125 bytes, 1000 frames | 1000 of 1000 | 1000 of 1000 |
| Channel 0, 20 bytes, 200 frames | 200 of 200 | 200 of 200 |
| Channel 24, 20 bytes, 200 frames | 200 of 200 | 200 of 200 |
| Signal strength, mean over the first row's frames | -13 dBm | -14 dBm |

Both kits sending 1000 frames at the same time, receivers on, the second started 0.3 s after the first: both counted 1000 as sent and both shells still answered. Kit 1 received all 1000 of kit 2's frames; kit 2 received only the first 28 of kit 1's, as many as were sent before it began to send itself. Afterwards 100 of 100 arrived each way.

A kit cannot hear while it sends. Both kits send every 11 ms, so the offset between them hardly changes during a run, and an unlucky one loses frame after frame. Two further tests the same evening, with the same image written again, fit that and not a receiver that stays off after a send:

- Different gaps, 10 ms on one kit and 13 ms on the other, so that the offset keeps changing: each kit received 88.5 to 90.4 % of the other's frames, the misses spread over the run.
- The same gap, five more runs, without touching the receivers: nine of the ten counts were 1000 of 1000. In the tenth, a kit missed the other's first 531 frames and then received all 469 that were left, while it was still sending itself. Afterwards 100 of 100 each way.

Test carrier (`radio cw on`), each kit in turn: the other kit read -79 to -87 dBm before, -12 to -13 dBm with the carrier on, and -80 to -85 dBm after it, then received 100 of 100 frames. While one kit sent 20,000 frames without a gap, the other, its receiver on, switched its carrier on and off ten times; every command was answered, in both directions, and it went on receiving after each.

Carrier sense (`radio cca`), five times on each kit with neither sending: at the default threshold of -80 dBm kit 1 answered `busy` every time and kit 2 `clear` every time; at -60 dBm (`radio cca -60`) both answered `clear` every time. Kit 1 read -79 to -83 dBm with nothing sending, which is about the default threshold, so `busy` on such a kit does not by itself mean that another radio is sending.

`hello`:

| What was run | Result |
|---|---|
| Default image, written as under Flashing: CCFG unchanged after the write | read back equal |
| The same, started after a pin reset | 3 of 3 printed the banner and the hello line |
| On the lab's kit | 3 of 3 pin resets and one cold power-up (note at the top) |

## Licences

Source files in this folder are Apache-2.0, like Zephyr, unless the file says otherwise; the text is in `LICENSE`. Each source file carries its own SPDX line and a copyright line, except the generated pair below; files that started from an upstream file keep that author's line and are listed in the table.

- **BSD-3-Clause and Apache-2.0:** `drivers/ieee802154/board_antenna_lp_em_cc1354p10_1.c` has parts of a Zephyr board file (Apache-2.0) and of the antenna switch code that Texas Instruments' SysConfig tool generates for this kit (BSD-3-Clause; TI's notice is at the top).
- **BSD-3-Clause, not Apache-2.0:** `drivers/ieee802154/subg_phy_cc13x4.c` and `.h` hold parts of Texas Instruments' `src/radio.c` from `ot-ti`, by way of `radio_subg.c`; TI's notice is at the top of both. `drivers/ieee802154/syscfg/ti_radio_config.c` and `.h` are the output of Texas Instruments' SysConfig tool, unedited; they carry no notice of their own, and `LICENSE-TI-BSD-3-Clause.txt` and `SOURCE` beside them give it. This folder's author did not write the generated pair.
- The files under `third-party/zephyr-pr-116784/files`, at the top of this repository, are Texas Instruments' files from Zephyr pull request #116784, Apache-2.0, kept unchanged with their own copyright and SPDX lines (two small board description files carry neither); `SOURCE.md` beside them (with `LICENSE`) says where they come from. This folder's author did not write them.
- The three files under `patches/` change a file of that pull request, which is Texas Instruments' and Apache-2.0; each patch names that at its top and is offered under the same licence.
- The build uses TI's RF driver from `hal_ti` and device files from TI's SDK. None of them is in this folder; their own licences apply to them.

| File here | Started from | Changed |
|---|---|---|
| `soc/ti/cc13x4_cc26x4/CMakeLists.txt` | `soc/ti/simplelink/cc13x4_cc26x4/CMakeLists.txt` of the pull request | Paths into the patched copy; `power.c` always compiled; `ccfg.c` and `ccfg.ld` left out |
| `hal/subg_clockp_zephyr.c` | parts of `kernel/zephyr/dpl/ClockP_zephyr.c` of `hal_ti` | Object size, a 10 us tick, a wrapper for the semaphore timeout |
| `dts/arm/ti/cc13x4_cc26x4_periph_base.dtsi` | parts of Zephyr's `dts/arm/ti/cc13xx_cc26xx.dtsi` | Register addresses and interrupts of this family |
| `boards/ti/lp_em_cc1354p10_1/lp_em_cc1354p10_1_bench.overlay` | parts of `boards/ti/common/launchxl.dtsi` | Pins of this kit |
| `drivers/ieee802154/subg_phy_cc13x4.c`, `.h` | `cc1354p10/subghz/ot-ti-subg/radio_subg.c`, itself from `src/radio.c` of `ot-ti` | The OpenThread parts left out; receiving goes on after a good frame; eight receive buffers |
| `drivers/ieee802154/board_antenna_lp_em_cc1354p10_1.c` | parts of Zephyr's `boards/ti/common/board_antenna.c`; which signal drives which pin, and two comments, from `ti/drivers/.meta/rf/RF.Board.c.xdt` of TI's SDK | Pins of this kit, set through driverlib, because two of them are above DIO31 |

`app/radio_ping/`, `drivers/CMakeLists.txt` and `Kconfig` were written for this folder; no upstream lines are in them.

## Credit

By rupolom. Built with AI assistance (Claude from Anthropic); noted for anyone who builds on this later.
