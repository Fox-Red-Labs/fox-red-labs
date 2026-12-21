# S1G (sub-1 GHz) IEEE 802.15.4 radio driver for Zephyr on the CC1354P10

A Zephyr `ieee802154` driver for the S1G radio of TI's CC13x4 family, written and run on the CC1354P10. With it, Zephyr's OpenThread runs over the S1G radio as a full Thread device and as a sleepy end device. Sleepy is meant in Thread's sense: the device polls its parent. `app/ot_net` sets `CONFIG_PM=n`, so the chip itself does not go into a low-power state, and no current was measured. The UART driver and the SoC files here were also run in a radio co-processor for a host; that image used the FreeRTOS driver's source file built under Zephyr, not this driver.

This is not a TI release and not standard Thread. The air interface uses IEEE 802.15.4g MR-FSK framing with 2-GFSK at 500 kbps (the `2gfsk500kbps154g` setting of TI's tools, which is not one of the rates the standard lists), on channel page 23: 25 channels at 903 + n MHz, so 903 to 927 MHz. In its S1G builds `app/ot_net` leaves eight of them out of OpenThread's channel mask (5, 8 to 10, 13, 16 to 18; see `app/ot_net/s1g_band.cmake`), which leaves 17. Those centre frequencies lie in the 902 to 928 MHz range, which the United States, and some other countries in whole or in part, open to unlicensed devices under technical rules of their own; Europe does not open that range as a whole. No regulatory testing was done and nothing here shows that these settings meet any country's rules; using it lawfully where you are is up to you. It is not a certified Thread implementation and was not built to become one. It was run only between CC1354P10 kits; no claim is made that it interoperates with any other vendor's S1G device.

It is the Zephyr counterpart of `radio_subg.c`, an OpenThread radio file by the same author for the same radio under TI's `ot-ti` (FreeRTOS), itself modified from `ot-ti`'s `src/radio.c`. That file is not in this folder (it is in this repository under `cc1354p10/subghz/ot-ti-subg/`); comments here cite its functions by name. The PHY core is derived from it. The driver above the PHY core was written to behave the same way and shares no code with it. The two were run against each other.

## Files

| File | What it is |
|---|---|
| `drivers/ieee802154/ieee802154_cc13x4_subg.c` | The driver: Zephyr's `ieee802154` radio API on top of the PHY core |
| `drivers/ieee802154/subg_phy_cc13x4.c`, `.h` | PHY core: raw frames, clear channel assessment, a 64-bit radio clock, timed transmit and timed receive windows, through TI's RF driver. Uses nothing from Zephyr. Derived from `radio_subg.c`; TI's notice is kept at the top |
| `drivers/ieee802154/subg_driver_stats.h` | Counters the driver keeps, for a shell command or a display |
| `drivers/ieee802154/subg_ot_aes.c`, `.h` | Optional faster AES block path for OpenThread's frame security (see Timing) |
| `drivers/ieee802154/board_antenna_lp_em_cc1354p10_1.c` | RF driver settings and antenna switch for the LP-EM-CC1354P10-1 kit |
| `drivers/ieee802154/syscfg/ti_radio_config.c`, `.h` | Radio settings: unedited output of TI's SysConfig tool; `SOURCE` beside them says from what |
| `dts/bindings/ieee802154/ti,cc13x4-ieee802154g.yaml` | Devicetree binding of the radio node |
| `drivers/serial/uart_cc13x4_fifo.c` | Zephyr's UART driver for this family with the hardware FIFO on (`CONFIG_UART_CC13X4_FIFO`); it was run with a radio co-processor application at 921600 baud, which is not in this folder |
| `hal/CMakeLists.txt`, `hal/subg_clockp_zephyr.c` | Builds TI's driverlib, Power driver and OS layer for this chip (the RF driver's sources are added in `drivers/CMakeLists.txt`); a clock layer that fits the room TI's drivers reserve for it |
| `drivers/ieee802154/ot_utils.cmake` | For an application: adds the OpenThread helper sources the driver needs at Thread 1.2 or later |
| `subsys/subg_join/` | Optional: joins a Thread network at boot through the MeshCoP joiner, with retry. `join.conf` turns it on; `joiner.conf` adds only the joiner and its shell command |
| `subsys/subg_range/` | Optional (`CONFIG_SUBG_RANGE`): a range test over Thread from the shell, both ends in one image: pings with the signal strength and link quality of each reply, the neighbour table, the transmit power. Uses OpenThread's public API |
| `subsys/subg_diag/` | Optional (`CONFIG_SUBG_DIAG`): a Thread node's state and counters gathered into one structure, with a shell command and a periodic one-line report |
| `drivers/ieee802154/ieee802154_cc13x4_2g4.c`, `.h`, `Kconfig.cc13x4_2g4`, binding `ti,cc13x4-ieee802154.yaml` | A 2.4 GHz 802.15.4 driver for the same chip, from Zephyr's driver for the CC13x2/CC26x2; Thread 1.1 level. Not described further here |
| `drivers/flash/`, `drivers/watchdog/`, `drivers/spi/`, `drivers/gpio/` | Flash, watchdog, SPI and upper GPIO port drivers for this family, where Zephyr's in-tree drivers for the CC13x2/CC26x2 do not fit |
| `compat/chip/` | Three small headers a Matter build needs with Zephyr v4.5.0 |
| `Kconfig`, `CMakeLists.txt`, `drivers/CMakeLists.txt`, `zephyr/module.yml` | The Zephyr module that holds the above. |
| `soc/ti/cc13x4_cc26x4/` | SoC wrapper: Kconfig files, CMake, `soc.yml` and two headers that let the SoC files of the pull request named below be used from outside the Zephyr tree |
| `dts/arm/ti/cc13x4_cc26x4_periph_base.dtsi`, `cc13x4_cc26x4_periph_more.dtsi`, `cc13x4_cc26x4_periph.dtsi`, `dts/bindings/` | Devicetree nodes and bindings for the peripherals the pull request's files leave out: pin control, the first GPIO port and UART0 in the first file, the rest in the second; the third includes both |
| `boards/ti/lp_em_cc1354p10_1/` | Overlays and settings for the LP-EM-CC1354P10-1 kit: the `_bench` files (`_bench.conf`, `_bench.overlay`, `_bench_periph.overlay`) are merged into every build for this board; the two `_ccfg` files only with `--ccfg`, and they put the chip's customer configuration into the image (see Flashing); the others are optional (external flash, second SPI bus, a display, an Ethernet controller) |
| `third-party/zephyr-pr-116784/` at the top of this repository, not in this folder | Not this folder's own work: 22 files of the Zephyr pull request named below, unchanged, with the Apache-2.0 text and a `SOURCE.md` that says what they are and lists the first 12 characters of each file's git blob id. They add the chip and the board to Zephyr |
| `patches/` | Three small patches to `power.c` of the pull request; each says at its top what it changes and why. `build.sh` applies them to a copy, never to the files under `third-party/` |
| `build.sh`, `tools/make-hal-overlay.sh`, `tools/fetch-inputs.sh` | The build script (its header lists the options and the folders it expects), a helper that lays out the device files for it, and a script that fetches the build inputs into a new folder |
| `app/hello/` | Smallest application: banner on the console, LED toggle. No radio. Shows that the SoC files, device files, patches and board files build and boot |
| `app/radio_ping/` | Raw frames from a shell through the PHY core alone: tune, send, receive, signal strength, test carrier |
| `app/ot_net/` | OpenThread on Zephyr's network stack through the driver, with the `ot` shell. `2g4.conf` and `2g4.overlay` switch it to the 2.4 GHz driver; `sed.conf` builds it as a sleepy end device. `app.overlay` (Zephyr merges it) and `final.overlay` (`build.sh` merges it) go into every `ot_net` build |
| `LICENSE` | The Apache-2.0 text |

## What it needs

As of Zephyr v4.5.0 there is no merged support for the CC13x4 family. This folder was built against the following, none of which is in it:

| Input | Revision used | Where `build.sh` looks for it |
|---|---|---|
| Zephyr | v4.5.0 | `$SUBG_ZEPHYR_TI/zephyr` |
| Zephyr SDK | 1.0.1 (its `arm-zephyr-eabi` toolchain and its `dtc`) | `$SUBG_ZEPHYR_TI/zephyr-sdk-1.0.1` |
| Python with the packages the build uses (west, pyelftools, PyYAML, pykwalify, jsonschema, packaging, anytree, intelhex) | a virtual environment | `$SUBG_ZEPHYR_TI/py` |
| Zephyr modules `hal/cmsis_6`, `hal/cmsis`, `lib/picolibc`; for `app/ot_net` also `lib/openthread`, `crypto/mbedtls`, `crypto/tf-psa-crypto`; for a board other than `lp_em_cc1354p10_1` also `hal/ti` | as Zephyr v4.5.0's `west.yml` names them | `$SUBG_ZEPHYR_TI/modules/` |
| The SoC and board files of Zephyr pull request #116784 (open and not merged when this was written) | commit `846c959063bf`, the head of the pull request's source branch on 2026-12-12. The pull request has been force-pushed since and no longer contains that commit, so the files the build reads, 22 of the 27 the pull request changes, are kept in this repository unchanged | `third-party/zephyr-pr-116784/files` at the top of this repository, two levels up from this folder; `TI_PR_116784_SRC` names another copy |
| CC13x4/CC26x4 device files (driverlib sources, register headers, RF patches, start-up files, CMSIS header, ROM files) | TI's SimpleLink CC13xx/CC26xx SDK 8.30.01.01: the GitHub repository `TexasInstruments/cc13xx_cc26xx_sdk` at tag `lpf2-8.30.01.01` (commit `5b31d0a49033`), which is what `tools/fetch-inputs.sh` uses; or TI's download page; or the copy inside a TI Matter checkout | `$CC13X4_HAL`, default `$SUBG_ZEPHYR_TI/hal-cc13x4`; `tools/make-hal-overlay.sh` makes it from an SDK tree named by `SUBG_SIMPLELINK_SDK` |
| TI's Power driver, RF driver and OS layer for Zephyr | `zephyrproject-rtos/hal_ti` at commit `5e2cb42ecb5c` (its `master` on 2026-11-23), folder `simplelink_lpf2`; not the `hal_ti` revision Zephyr v4.5.0 pins | `$HAL_TI_LPF2`, default `$HOME/hal_ti/simplelink_lpf2` |
| `cmake`, `ninja` and `patch` | as Zephyr v4.5.0 requires | on the `PATH` that `build.sh` sets (it replaces `PATH`, it does not extend it): the Python environment, `$HOME/opt/bin`, `/usr/local/bin`, `/usr/bin`, `/bin` |

`SUBG_ZEPHYR_TI` defaults to `$HOME/zephyr-ti`. Build folders go under `$SUBG_ZEPHYR_BUILD`, default `$HOME/zephyr-build`. No `west` workspace is used: the script passes the module list to CMake itself. The workspace the results were made with was put together by hand, without `west`; a `west` workspace at v4.5.0 should have the same Zephyr tree and modules, but the script was not run against one.

### Fetching the inputs

`tools/fetch-inputs.sh` fetches everything in the table except `cmake`, `ninja` and `patch` into one new folder. Run it from the folder this README is in:

```
SUBG_ZEPHYR_TI=$HOME/zephyr-ti tools/fetch-inputs.sh
export SUBG_ZEPHYR_TI=$HOME/zephyr-ti
export HAL_TI_LPF2=$SUBG_ZEPHYR_TI/hal_ti/simplelink_lpf2
```

It refuses if the folder exists, deletes nothing outside the new folder, needs no root and does not use `west`. It puts `hal_ti` inside the folder, which is why the `HAL_TI_LPF2` line is needed (`build.sh` looks under `$HOME` otherwise); when it finishes it prints both `export` lines with the folder's full path, so use those if you named another folder. Linux on x86-64 only. If it stops part-way it says so and leaves the folder; remove the folder and run it again. The folder's path must have no spaces. It needs `curl`, `git` (2.25 or later; the whole script was run with 2.25.1 only, see below), `tar` with `xz`, `sha256sum` and a `python3` that can make a virtual environment (on Debian and Ubuntu that takes the `python3-venv` package; `SUBG_HOST_PYTHON` names another one). It does not check the Python version; the test used 3.12, and the machine's own `python3` there (3.8) was not used.

What it downloads, about 450 MB, with the folder ending near 3.3 GB: from GitHub, the source archive of Zephyr's v4.5.0 tag; the Zephyr SDK 1.0.1 release files (minimal bundle, `arm-zephyr-eabi` toolchain, host tools) and the release's checksum file; a source archive of each of the seven modules at the commit Zephyr's `west.yml` pins (`hal_ti` among them, into `modules/hal/ti`); a second `hal_ti` archive, at the newer commit the table names, into `hal_ti/`; and a partial clone of `TexasInstruments/cc13xx_cc26xx_sdk` at tag `lpf2-8.30.01.01`; from the Python package index, the packages the build uses. It runs the Zephyr SDK's own host-tools installer inside the folder; it does not run the SDK's `setup.sh`. What it checks: the SDK archives against the release's checksum file, the TI SDK checkout's commit id by its first 12 characters, and for `hal_ti` only that the archive's top folder carries the expected commit id. The Zephyr, module and `hal_ti` archive contents are not checked against a checksum, and the Python packages are not pinned to versions.

First run, 2026-12-20, under WSL (Ubuntu 20.04, git 2.25.1), into a new folder. The fetched Zephyr tree, the seven modules, the pull request's 27 files, the device files (`hal-cc13x4/source`) and `hal_ti`'s `simplelink_lpf2` folder compared equal, in file names and contents, to the workspace the results were made with (that workspace was put together by hand, as described above). The Zephyr SDK and the Python packages were not compared; the packages are not pinned. Five images were then built from the fetched folder: `hello`, `radio_ping`, `ot_net` as in the third command under Building, `ot_net` with the three options of the `ot_net-tools` command there, and `ot_net` with `--out ot_net-2g4 --conf app/ot_net/2g4.conf --overlay app/ot_net/2g4.overlay`. The `join.conf` build was not tested. The `zephyr.hex` of `hello` and of `radio_ping` were identical to ones from that workspace (`hello` compared line by line with an earlier build; `radio_ping` by its checksum against a build of 2026-12-13). The `ot_net` image differs: of its 688 objects, 637 were equal; 50 differ and contain the fetched folder's path, and one differs and contains OpenThread's build time. Those 51 were not compared further, so it was not checked that the path and the time are their only differences. The other two Thread images (tool options, 2.4 GHz) were not compared with earlier builds at all.

The script was changed after its first run: a stop message, a step that makes a relative folder name work, `--no-cache-dir` for `pip` and `--no-filters` for `git hash-object`. That version was run once more with a relative folder name: the fetched trees (not the SDK or the Python environment) equalled the first run's, and `hello` built to the same image; the other four were not rebuilt. A further set of changes followed: the overlay script's two error messages go to standard error, the host-tools installer's output goes to `dl/hosttools-install.log` and a failure stops the script with a message, one more `mkdir` (the SDK's `hosttools` folder), and a setting meant to keep the TI SDK's sparse checkout in non-cone mode on newer git. That version was run a third time into a new folder: the Zephyr tree, the seven modules, the 27 files, the device files and `hal_ti` again equalled the workspace's, the five images above were built again, and `hello` and `radio_ping` were again identical to the earlier ones; the other three images have the same FLASH and RAM sizes as in the first run and were not compared otherwise. The overlay script's two error messages were triggered by hand (a missing SDK path; an existing `hal-cc13x4` folder) and each was seen on standard error; the installer's failure message was not triggered. Of the fetch script's refusals, only the one for an existing folder was triggered (in the second run); its stop message and its other refusals were not.

One change came after the third run. That run used git 2.25.1 only; tried by itself with git 2.54, the sparse-checkout setting did not take effect (`git sparse-checkout set` chose cone mode and also checked out the repository's root files). The script now writes the pattern file itself. That version was not run whole until the fourth run below. Its TI SDK step alone was run with git 2.25.1 and with git 2.54: both checked out only the device folder, at the expected commit, and with git 2.25.1 the device files made from it equalled the workspace's.

A second change came on 2026-12-21: the step that fetched the pull request's 27 files was taken out, because the files the build reads are now kept in the repository (`third-party/zephyr-pr-116784`). The script with both changes, which is the one in this folder, was then run a fourth time into a new folder (2026-12-21, git 2.25.1). It finished, made no folder for the pull request's files, and left 440 MB of downloads in a folder of 3.3 GB. The TI SDK checkout held only the device folder. The Zephyr tree, the seven modules, the device files and `hal_ti` again equalled the workspace's. Six images were built from that folder with the kept pull request files: `hello` without `--ccfg`, and with `--ccfg` (see Flashing) `hello`, `radio_ping`, `ot_net`, `ot_net` with the tool options and the 2.4 GHz build. `hello` with `--ccfg` was identical, line by line, to the image that was run on hardware, and `radio_ping` with `--ccfg` had the checksum of the build of 2026-12-13. The three Thread images had the same FLASH and RAM sizes as in the first run and were not compared otherwise. The `join.conf` build was not made in this run. With git 2.54 only the TI SDK step has been run.

Of the images built from the fetched folders, one was flashed: the `hello` without the CCFG from the fourth run, which is the file written in the check under Flashing. The Results below were measured with images built from the author's own workspace. Already on the machine and not fetched: `python3` 3.12 (named with `SUBG_HOST_PYTHON`), `cmake` 3.28, `ninja` 1.12 and `patch`.

What this folder's comments say about the pull request, `hal_ti`, Zephyr and TI's SDK was read from those sources at the revisions in this table, or seen on the kit named under Results; none of it was reported to or confirmed by their maintainers.

About the pull request: #116784 was opened from a personal fork; its files carry Texas Instruments' copyright. It is an open pull request, not a TI release, and where comments here say "TI's PR" they mean that. Its branch has been rewritten since the commit used here: by 2026-12-21 it had been force-pushed twice and that commit was no longer one of its commits. The files this folder's build reads are therefore kept in this repository, unchanged, under `third-party/zephyr-pr-116784/files` at its top; `SOURCE.md` beside them gives the commit, each file's git blob id, and the five files of the pull request that are left out because the build does not read them. The pull request's later versions were not tried. The kept files were checked two ways on 2026-12-21: each has the git blob id recorded when it was fetched, and the six builds named under Flashing, made from the kept files with `--ccfg`, gave the same hex files as when they were made, in the author's workspace, from the copy fetched there on 2026-12-12.

Using another copy of the pull request's files: set `TI_PR_116784_SRC` to a folder that holds them with their Zephyr paths. `build.sh` remakes its patched copy whenever a file or a patch has changed.

Device files: `tools/make-hal-overlay.sh`, run with `SUBG_SIMPLELINK_SDK` set to the path of an SDK 8.30.01.01 tree, copies them and refuses if the target exists. In its own fresh copy it removes `driverlib/bin` (prebuilt libraries; the build compiles driverlib from source). It also copies the SDK's licence text from the top of the SDK tree when that file is there, and the `SOURCE` note it writes says whether it did. Run from `tools/fetch-inputs.sh` it does not: that script checks out only the device folder, so no licence text is beside the device files it makes. The licence file is at the top of the SDK repository at the tag named above; each device file also carries its own notice. The helper's two cases (licence text there, and not there) were run on 2026-12-21 against a local SDK tree; the copied device files equalled the workspace's both times.

Versions are mixed, as they were on the author's machine: the S1G radio settings were generated by Radio Config 1.18.0 (SDK 7.40.00.77); the device files and RF patches are from SDK 8.30.01.01; the drivers in `hal_ti` at that commit are at the SDK 8.33 level.

Upstream: the three patches under `patches/` have not been sent to pull request #116784.

## Building

With the inputs in place, on Linux (written and run under WSL):

```
./build.sh hello --pristine
./build.sh radio_ping
./build.sh ot_net
./build.sh ot_net --conf subsys/subg_join/join.conf -- -DCONFIG_SUBG_JOIN_PSKD=\"$CODE\"
./build.sh ot_net --out ot_net-tools -- -DCONFIG_SUBG_RANGE=y -DCONFIG_SUBG_DIAG=y -DCONFIG_IEEE802154_CC13X4_SUBG_RX_GATE=y
./build.sh ot_net --out ot_net-sed --conf app/ot_net/sed.conf
```

The first argument is a folder under `app/` or the path of any application folder. The image is `$SUBG_ZEPHYR_BUILD/<name>/zephyr/zephyr.hex`; `<name>` is `zephyr-<app>-<board>` unless `--out <name>` gives another. `$CODE` is a shell variable you set to the joiner code you choose (6 to 32 characters, digits and capitals without I, O, Q, Z); no example value is given here. The script's header lists the other options; one of them, `--ccfg`, puts the chip's customer configuration into the image as well (see Flashing below). Two more variables, `SUBG_EXTRA_PATH` and `SUBG_PYTHON`, put another tool folder first on the `PATH` and name another Python.

These commands give images without the chip's customer configuration (CCFG). The Results below were measured with images that carried it, which `--ccfg` builds; Flashing says what each kind of image writes and which of them has run.

Thread roles: `app/ot_net` builds a full Thread device, and with `sed.conf` a sleepy end device that can also be a CSL receiver (`CONFIG_OPENTHREAD_FTD=n`, `CONFIG_OPENTHREAD_MTD=y`, `CONFIG_OPENTHREAD_MTD_SED=y`, `CONFIG_OPENTHREAD_CSL_RECEIVER=y`, all OpenThread's own options). The sleepy and CSL runs under Results were made on 2026-12-13 with images built from `app/ot_net` with those four options given on the command line; the build records of that day show the four set and the poll period at OpenThread's default. `sed.conf` was written on 2026-12-21 to hold them. The image built with `sed.conf` was built that day, with and without `--ccfg` (FLASH 320,272 bytes, RAM 83,024), and not run; its `.config` has the same option lines as a sleepy build of 2026-12-13, apart from the CCFG option, which did not exist then. The radio co-processor runs under Results used an application that is not in this folder, built on the FreeRTOS driver's source file.

What the script does for the board `lp_em_cc1354p10_1`: it copies the pull request's files from `third-party/zephyr-pr-116784/files` at the top of this repository, two levels up from this folder (if a folder of that name is inside this one, as in a copy of this folder taken out by itself, that one is used) to `$SUBG_ZEPHYR_BUILD/ti-pr-116784-patched` and applies the three patches to the copy (the kept files are never edited); it then runs CMake with that copy as board and devicetree root, this folder as an extra Zephyr module, and the board's `_bench` files merged in (`_bench.conf` and `_bench.overlay`, then every `_bench_*` file beside them; with `--ccfg` the two `_ccfg` files after those).

What it deletes: with `--pristine`, the build folder `$SUBG_ZEPHYR_BUILD/<name>`; and the patched copy whenever it is remade. `--out` takes a plain folder name only.

### Flashing, and what an image writes

This folder has no flash script. Images were written over the kit's XDS110 probe with TI's UniFlash command-line tool (`dslite`). `west flash` was not used or tried; the pull request's `board.cmake` names a J-Link runner.

**The default image leaves the CCFG alone.** An image built with the commands above holds main flash only. It has nothing at 0x50000000, where the CCFG is, and a flat `zephyr.bin` is made beside the hex. A chip it is written to keeps the CCFG it has, the serial bootloader setting included, provided the flash tool erases only what it writes. Such an image has not been started from a cold power-up; see the table and the paragraph after it before relying on one. Before the first write, read the chip's main flash and its CCFG to files and keep them (the check below read them with the debug server's memory save; no command for that is given here). Use the tool's setting that erases only the sectors being written (UniFlash calls it "Necessary Sectors Only"). Do not erase the whole chip, and do not use an erase setting that covers more: neither was tried here, and either should be expected to clear the CCFG. The `ccfg.c` of TI's SDK (`startup_files/ccfg.c` in the device files) says in a comment that the ROM boot loader is called when the CCFG's image-valid field does not hold a valid vector table address, so a chip with a blank CCFG should not be expected to start such an image; that was not tried here either.

The one write of such an image that was checked: `hello`, 2026-12-21, one kit. The kit's CCFG had been written by a FreeRTOS image built with TI's SDK and selects the low-frequency crystal. The image was the `hello` build of the first command under Building (`zephyr.hex`, 56,002 bytes, main flash 0x0 to 0x4D9F); the file written came from a folder made by `tools/fetch-inputs.sh` (the fourth run above) and is byte for byte what the author's workspace builds (the two hex files were compared on 2026-12-21: no line differs).

| Step | What was seen |
|---|---|
| The CCFG (2 kB at 0x50000000) read twice before the write | the two reads equal |
| Write with UniFlash's `dslite` 9.7.2: `dslite.bat --config=<ccxml> -f -v zephyr.hex`, without `-b Erase` (that option asks `dslite` for an erase action before loading); erase setting "Necessary Sectors Only (Retain untouched content within sector)" | verification passed |
| The CCFG read back after the write | equal, byte for byte, to the copy from before |
| Start after a pin reset, console on the probe's UART at 115200 | 3 of 3: `*** Booting Zephyr OS build 4.5.0 ***`, then `Hello World! lp_em_cc1354p10_1/cc1354p10` |
| Start after a cold power cycle | not tested |
| The LED | not looked at |

So on that kit the write left the CCFG alone, and the image started after a pin reset with a CCFG this folder did not write. Not shown: a start from a cold power-up. A comment in the pull request's `ccfg.c` says the device hung at cold power-up when the CCFG selects the low-frequency crystal, as this kit's does and as a CCFG made from TI's SDK defaults does; power was not cycled, so that case is open. Main flash was also read before the write, and the image that had been on the kit was put back afterwards the same way; the CCFG was again equal to the first copy. A kit whose CCFG had been written by a `--ccfg` image from this folder was not tried with an image without it. The command needs a target configuration file (`.ccxml`) for the kit and its probe, which UniFlash makes; none is in this folder.

On the console after a start, 115200 baud on the probe's UART: `hello` prints the two lines in the table; `radio_ping` prints `radio_ping: type 'radio open', 'radio ch 8', 'radio rx on'` after the Zephyr banner (read from its source); `ot_net` gives a shell with the `ot` command, and on the runs of 2026-12-12, after a dataset was set and `ot ifconfig up` and `ot thread start` were given, the device attached as a child and then became a router (`ot state`). Those `radio_ping` and `ot_net` runs were with images that carried the CCFG.

**`--ccfg` replaces the CCFG.** With `--ccfg` the image also contains the CCFG, built from the pull request's `ccfg.c` with the pull request's Kconfig and devicetree defaults and the values of the two `_ccfg` board files here. Flashing that image replaces the CCFG on the chip. As the files here are set, that means: the ROM serial bootloader is turned off (`ccfg.c` enables it only with `CONFIG_SOC_SERIES_CC13X4_CC26X4_BOOTLOADER_ENABLE`, which nothing in this folder sets); the low-frequency clock becomes the RC oscillator; the crystal capacitor value is set to 0xD5; and the TrustZone flash boundary is set. No `zephyr.bin` is made. If your board's CCFG or bootloader setting must be kept, do not flash a `--ccfg` image. The CCFG also holds the chip's debug-access and flash-protection fields; check what `ccfg.c` puts there before flashing a board you cannot afford to lose. To go back, write the CCFG you saved before the first write; no other recovery procedure is given here. The option is here because every result below was measured with such an image.

**What was built and what was run.** Every result below was measured with an image that carried the CCFG. `--ccfg` came later, on 2026-12-21, and was checked by building, with the build date fixed. Six builds were used: the first five commands under Building (not the `sed.conf` one), and the 2.4 GHz build (`ot_net` with `--out ot_net-2g4 --conf app/ot_net/2g4.conf --overlay app/ot_net/2g4.overlay`). Each was built three times: before `--ccfg` was added, after it with `--ccfg`, and after it without. Each `--ccfg` hex equalled the hex from before the change, and the built devicetree was the same. Each image without `--ccfg` had the same main-flash contents, no record at 0x50000000, and a devicetree that differed only in the node that sets the TrustZone boundary. The six `--ccfg` builds were made once more that day from a copy that held only the files of this folder: the same six hex files again. Of the images without `--ccfg`, only `hello` has been flashed, once (above); the radio and Thread images without the CCFG have not run. The CCFG the results were taken with selects the low-frequency RC oscillator and sets the crystal capacitor value.

## What the driver does

- Address filter and immediate acknowledgement in software, in the driver's receive thread.
- Transmit waits for the acknowledgement. Clear channel assessment is a separate call; backoff and retries stay in OpenThread.
- Energy scan by sampling the received signal strength.
- With OpenThread at Thread 1.2 or later: transmit security with the radio's own frame counter, enhanced acknowledgements secured like the frame they answer, timed transmit, and time stamps on the radio clock.
- With `CONFIG_OPENTHREAD_CSL_RECEIVER`: receive slots on the radio clock with the receiver off in between, and the CSL information element in enhanced acknowledgements and in the device's own frames.

Options are in `Kconfig` under `IEEE802154_CC13X4_SUBG`: default channel, acknowledgement timeout, clear channel threshold, thread priority and stack, CSL accuracy, counters, and the receive gate (a test aid, see Results).

## Results

All runs were on the author's own LP-EM-CC1354P10-1 kits, two side by side, each on its own XDS110 probe. They are a contributor's report: values were read from the serial console, and the logs are not in this folder. The numbers are not rows in this repository's results store (`data/results/`): they were taken on the author's bench before this folder was offered, without that store's format. Unless it says otherwise, the other kit ran the FreeRTOS driver named above as a Thread leader.

The kit that ran the FreeRTOS driver reads a raised noise floor (about -74 dBm against about -80 dBm on the other), so its clear channel threshold was set to -60 dBm for these runs (`ccathreshold -60` on its OpenThread console). With the default threshold, pings were lost in earlier attempts; the reading taken from that, not shown separately, is that the kit's clear channel check held back its own transmissions. In the Zephyr driver the threshold is a build option, `CONFIG_IEEE802154_CC13X4_SUBG_CCA_THRESHOLD`.

| What was run | Result |
|---|---|
| Raw frames between the PHY core and the FreeRTOS driver, each direction | 1000 of 1000 |
| Full Thread device at Thread 1.1 and at Thread 1.4: attach to the leader | attached |
| Sleepy end device: attach and poll | attached, after two driver faults were fixed (see below) |
| Sleepy end device as a CSL receiver, period 500 ms: pings from the leader | 20 of 20 |
| Radio co-processor (not this driver: the FreeRTOS driver's source file built under Zephyr on the SoC files and UART driver here) under OpenThread's posix host: pings at 500 and 1000 bytes | 20 of 20 and 10 of 10; a longer run 200 of 200 at 1000 bytes |
| The same radio co-processor: host sessions that ended with "no response", UART FIFO off | 8 of 26 |
| The same with `uart_cc13x4_fifo.c` | 0 of 28 |

Two faults found on hardware and fixed, kept here because the comments in the driver refer to them: an acknowledgement frame was handed to OpenThread with its read position at the end, so OpenThread never saw its contents; and the receiver was turned off after an acknowledgement with frame pending set, so a sleepy device heard none of the frames it polled for.

### The other parts of this folder

Same kits, same kind of report. Comments in the files that say "seen here" or "on hardware" refer to these runs; not every such remark has a row.

| Part | What was run | Result |
|---|---|---|
| `app/hello` with the SoC files, patches and board files | boot banner and line on the UART after reset, LED toggling | seen on two resets |
| `drivers/flash/soc_flash_cc13x4_cc26x4.c` | Zephyr's NVS sample | hung in its first write with Zephyr v4.5.0's driver (written for the CC13x2/CC26x2); with this one, values read back over four resets |
| `drivers/watchdog/wdt_cc13x4_cc26x4.c` | a test image that stops feeding | reset after 2 s and a new boot, six times in a row, after a power cycle; with the debug probe's session still attached the board did not start again. Zephyr v4.5.0's driver for the older watchdog block was only tried with the probe attached, so its failure to restart may have the same cause |
| `drivers/spi/`, `drivers/gpio/` and the external flash overlay | Zephyr's `jesd216` and `spi_flash` samples on the kit's SPI flash | id `c2 28 15` and the parameter table read at 1 MHz and at 4 MHz; erase, write and read-back of one sector at 1 MHz, on three boots |
| `drivers/ieee802154/ieee802154_cc13x4_2g4.c` with `app/ot_net` (`2g4.conf`), Thread 1.1 | attach to a FreeRTOS leader on 2.4 GHz, pings | router within 30 s; 64 bytes 20 of 20 each way, 500 bytes 20 of 20 each way; a later build 19 of 20 and 20 of 20 at 500 bytes |
| `subsys/subg_join/` with `app/ot_net` | join through a commissioner on the leader, then attach | joined 27 s after the joiner started; pings 20 of 20 each way |
| `app/radio_ping` | see the first row of the table above; test tone | the peer's signal strength rose from -83 to -13 dBm with the tone at 10 dBm |
| PHY core, transmit after a test tone | 100 frames sent after a tone | an earlier image without the retune in `subg_phy_tone()`: 0 of 100 reached the peer (every frame of that image was sent after a tone, so the tone is a suspect, not a shown cause); with the retune: 100 of 100 |
| Board files: LEDs and button | Zephyr's `button` sample | three presses and releases of BTN-1 reported, LED lit while it was held |
| Receive gate in the driver (`CONFIG_IEEE802154_CC13X4_SUBG_RX_GATE`, shell command `subg_gate`), a test aid that takes the radio away for a set time in every period; `app/ot_net` as a router, 50 pings of 64 bytes from the leader per setting, 2026-12-20, one run | absent 5, 10 or 20 ms in every 100 ms, 50 ms in every 100 or 200 ms, 100 ms in every 500 ms, 200 ms in every 1000 ms: 50 of 50 each; the leader's MAC retry count for the 50 pings was 1 with no gate and rose from 3 to 58 across those settings. 500 ms in every 2000 ms: 46 of 50, 106 retries. The router kept its role throughout. The times are the values given to the command; the stop and restart of receive come on top |

### Run with applications that are not in this folder

These used the drivers here under applications this folder does not contain, so they cannot be repeated from it. The radio co-processor rows in the first table are of the same kind. Same kits, same kind of report.

| What was run | Date | Result |
|---|---|---|
| `subsys/subg_range/` and `subsys/subg_diag/` in a router image, before they were moved into this folder | 2026-12-13 | range pings 20 of 20 at 64 bytes and at 500 bytes; the diagnostics printout complete, its driver counters equal to the driver's own command typed straight after; the periodic line and the counter reset worked. Since the move the two are built only |
| An image with both band drivers and the band kept in settings: change of band from the shell, then attach on 2.4 GHz | 2026-12-20 | came back after its own reset on each change; on 2.4 GHz a child after 2.2 s, pings to the leader 20 of 20 at 64 bytes and 10 of 10 at 500 bytes. On 2026-12-13 the same reset hung twice when a debugger reset had come before it; after a pin reset it did not |
| A Matter device over this driver, behind a border router whose radio co-processor ran the FreeRTOS driver: commissioning, commands, reset while commissioned, factory reset through Matter, commissioning again without erasing | 2026-12-20, two cycles | each step passed in both cycles |
| A sleepy Matter sensor over this driver, poll period 1000 ms: commissioning and four state reads | 2026-12-13 | passed; of 630 frames the device sent that asked for an acknowledgement, 64 got none; why was not looked into (the leader's kit is the one with the raised noise floor named above). Subscription and sleep current were not measured |

Built but not run on hardware: the display, Ethernet and second-SPI overlays under `boards/`; the LSB-first path of the SPI driver; the upper GPIO port as an input; the flash sector size was taken from TI's sources, not read from the chip. The CHIP glue under `compat/chip/` and the Bluetooth timing notes in `hal/subg_clockp_zephyr.c` belong to builds that are not in this folder.

## Timing

Zephyr v4.5.0's OpenThread platform runs each 16-byte AES block as one complete PSA cipher call. Sealing one enhanced acknowledgement that way took up to 4.3 ms on this chip. `CONFIG_SUBG_OT_AES_FAST` keeps expanded keys, which brought the longest seen down to about 1 ms; it wraps three functions of the platform file at link time and changes no Zephyr file. The driver starts self-timed frames a fixed time after deciding to send them (`CONFIG_IEEE802154_CC13X4_SUBG_SELF_TIMED_LEAD_US`): 2500 us by default, which assumes the fast path; use 5000 without it.

## Known limitations

- No link metrics information element in enhanced acknowledgements.
- No frame-pending source match table: frame pending is always set on acknowledgements to MAC commands.
- No radio power management.
- The PHY core opens at 10 dBm. Under OpenThread the power it asks for is applied at the next transmit; with Zephyr's defaults that was 0 dBm. There are no per-channel limits in the driver. Keeping within the rules of the band where it is used is up to the user.
- The test tone of the PHY core (`radio cw` in `app/radio_ping`) stays on until it is switched off; there is no time limit. While it is on the PHY core refuses to tune, send or receive. The driver under OpenThread has no tone or other diagnostic transmit path.
- The receive gate is a test aid: it holds the radio for the whole off time it is given (the period is limited to 60 s). A new setting or a stop (`subg_gate 0 0`) takes effect only after the cycle in progress, which can last about one period of the old setting. After a change made during a hold, the command itself prints a count of 0, and later counts include that one hold. It does nothing while the receiver is not on continuously. The run under Results was made before `subg_gate` checked its two values; the checked command is built, not run.
- `subsys/subg_range/` and `subsys/subg_diag/` show the S1G radio's transmit power and counters only in a build with the S1G driver; in a 2.4 GHz build (`2g4.conf`) they leave them out (built that way, not run). `subg_diag` requires that no thread is created while it walks the thread list.
- Bluetooth LE sharing the radio with this driver is not part of this folder and is not shown to work.
- An image built without `--ccfg` has not been started from a cold power-up. On a chip whose CCFG selects the low-frequency crystal, as TI's SDK default does, a comment in the pull request's `ccfg.c` reports a hang at cold power-up. `hello` started after a pin reset on such a kit, three times of three; power was not cycled, and the LED was not looked at. See Flashing.
- Range was not measured: the kits sat side by side.
- One board only. `board_antenna_lp_em_cc1354p10_1.c` and the radio settings are for the LP-EM-CC1354P10-1 kit.

## Licences

Source files in this folder are Apache-2.0, like Zephyr, unless the file says otherwise or is listed below; the text is in `LICENSE`. Each source file carries its own SPDX line and a copyright line, with these exceptions: the generated pair `drivers/ieee802154/syscfg/ti_radio_config.c` and `.h` carries neither and is covered by `SOURCE` and `LICENSE-TI-BSD-3-Clause.txt` beside it; the plain-text notes `SOURCE` and `modules.list` carry neither; and two include-only headers under `compat/chip/` (`autoconf.h`, `mbedtls/bignum.h`) carry no copyright line; files that started from an upstream file keep that author's line (the 2.4 GHz, flash, SPI, UART and GPIO drivers, the antenna file, `hal/subg_clockp_zephyr.c`, `dts/arm/ti/cc13x4_cc26x4_periph_base.dtsi` and `cc13x4_cc26x4_periph_more.dtsi`, the `_bench` and `_bench_periph` overlays and `soc/ti/cc13x4_cc26x4/CMakeLists.txt`).

- `drivers/ieee802154/subg_phy_cc13x4.c` and `.h` are BSD-3-Clause: the PHY core comes from `radio_subg.c`, which is modified from `src/radio.c` of TexasInstruments/ot-ti, and Texas Instruments' notice is kept at the top of both.
- `drivers/ieee802154/syscfg/ti_radio_config.c` and `.h` are unedited output of TI's SysConfig tool and carry no added header. They are Texas Instruments' under BSD-3-Clause, not under the Apache-2.0 default above: TI's SDK manifest lists the generator module under that licence and its templates carry the notice. The text is in `LICENSE-TI-BSD-3-Clause.txt` beside them, and `SOURCE` there says what they were generated from and what that reading rests on.
- The files under `third-party/zephyr-pr-116784/files`, at the top of this repository, are Texas Instruments' files from Zephyr pull request #116784, Apache-2.0, kept unchanged with their own copyright and SPDX lines (two small board description files carry neither); `SOURCE.md` beside them (with `LICENSE`) says where they come from. This folder's author did not write them.
- The three files under `patches/` change a file of Zephyr pull request #116784, which is Texas Instruments' and Apache-2.0; each patch names that at its top and is offered under the same licence.
- The override list, power table and set-up command in `ieee802154_cc13x4_2g4.c`, and the short comments on the override lines, are what the same TI tool (Radio Config 1.18.0) writes for this board's IEEE 802.15.4 PHY at 2.4 GHz, copied from the `ti_radio_config.c` it generates in `ot-ti`'s 2.4 GHz build; that generated file is not in this folder. The file's SPDX line is Apache-2.0 for the code; for that copied material the same BSD-3-Clause notice applies, and the comment at the top of the file names it.

Files that started from someone else's file (Zephyr v4.5.0 unless the row says otherwise), and what was changed:

| File here | Started from | Changed |
|---|---|---|
| `drivers/serial/uart_cc13x4_fifo.c` | `drivers/serial/uart_cc13xx_cc26xx.c` | Hardware FIFOs on, with the receive-timeout interrupt; own Kconfig option. Marked "FIFO:" |
| `drivers/ieee802154/ieee802154_cc13x4_2g4.c`, `.h`, `Kconfig.cc13x4_2g4` | `drivers/ieee802154/ieee802154_cc13xx_cc26xx.c`, `.h`, `Kconfig.cc13xx_cc26xx` | Set-up command, overrides and power table for this chip; receive moved to a thread and restarted when it ends; OpenThread start and stop. Marked "CC13x4:", "RX:", "OT:" |
| `drivers/flash/soc_flash_cc13x4_cc26x4.c` | `drivers/flash/soc_flash_cc13xx_cc26xx.c` | Own compatible; the wait before a write or erase |
| `drivers/spi/spi_cc13x4_cc26x4.c` | `drivers/spi/spi_cc13xx_cc26xx.c` | Register layout and clock set-up of this family's SPI block; sample delay |
| `drivers/gpio/gpio_cc13x4_cc26x4_hi.c` | parts of `drivers/gpio/gpio_cc13xx_cc26xx.c` | A second port for DIO32 to DIO47; no interrupts |
| `drivers/ieee802154/board_antenna_lp_em_cc1354p10_1.c` | parts of `boards/ti/common/board_antenna.c` | Pins and switch order of this kit |
| `dts/arm/ti/cc13x4_cc26x4_periph_base.dtsi`, `cc13x4_cc26x4_periph_more.dtsi` | parts of `dts/arm/ti/cc13xx_cc26xx.dtsi` | Register addresses and interrupts of this family; nodes for this folder's drivers |
| `boards/ti/lp_em_cc1354p10_1/lp_em_cc1354p10_1_bench.overlay`, `lp_em_cc1354p10_1_bench_periph.overlay` | parts of `boards/ti/common/launchxl.dtsi` | Pins of this kit |
| `soc/ti/cc13x4_cc26x4/CMakeLists.txt` | `soc/ti/simplelink/cc13x4_cc26x4/CMakeLists.txt` of the pull request | Paths into the patched copy; `power.c` always compiled; `ccfg.c` compiled only when asked for |
| `hal/subg_clockp_zephyr.c` | parts of `kernel/zephyr/dpl/ClockP_zephyr.c` of `hal_ti` | Object size, a 10 us tick, a wrapper for the semaphore timeout |

The build links TI's RF driver from `hal_ti` and device files from TI's SDK. None of them is in this folder; their own licences apply to them.

## Credit

By rupolom. Built with AI assistance (Claude Fable 5.2 from Anthropic); noted for anyone who builds on this later.
