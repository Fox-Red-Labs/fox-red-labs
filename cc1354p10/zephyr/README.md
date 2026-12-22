# Zephyr on the CC1354P10: SoC wrapper, board files and `hello` (first piece)

An out-of-tree Zephyr v4.5.0 module for the CC1354P10 on the LP-EM-CC1354P10-1 kit. This is the first piece of a larger Zephyr port that is offered in pieces: this one builds and starts `hello`, an application that prints a banner on the console UART and toggles the LED. It has no radio. Later pieces would add the S1G (sub-1 GHz) 802.15.4 radio driver and OpenThread on top of it (PHY core with a ping application, the Thread driver, a 2.4 GHz driver, then the peripheral drivers); none of that is in this piece.

As of Zephyr v4.5.0 there is no merged support for the CC13x4 family. The chip and board files come from Zephyr pull request #116784 (open when this was written), kept unchanged in this repository under `third-party/zephyr-pr-116784/`; this folder wraps them so they can be used from outside the Zephyr tree. It is a contributor's report from the author's own kits: it was built and run only on `hello`, only after a pin reset, and only without the chip's customer configuration (CCFG). Read Known limitations first.

## Known limitations

**Lab check (2026-12-22).** The lab built `hello` with these scripts, got the same `zephyr.hex`, and wrote it to an LP-CC1354P10-1 whose CCFG selects the low-frequency crystal. It started after 3 of 3 pin resets and after one cold power-up (USB unplugged for about 15 seconds; seen by the green LED blinking). The list below is the contributor's, from before that run.

- **An image built here has not been started from a cold power-up.** `hello` was started after a pin reset, three times of three, on one kit. Power was never cycled, because the bench had no way to cut a kit's power. On a chip whose CCFG selects the low-frequency crystal, as TI's SDK default does and as that kit's does, a comment in the pull request's `ccfg.c` reports a hang at cold power-up. Whether that applies to an image written the way this folder writes it is open.
- The LED was not looked at on the default image. (An earlier image of the same application, built with the CCFG, was seen toggling it; see Results.)
- Only `hello` was run. Nothing in this piece uses the radio.
- One board, one kit design. Only the author's kits were used; nothing was repeated on another bench.
- The two patch files here are for the pull request's `power.c`; a third comes with the radio piece. None has been sent to the pull request, which has been force-pushed since the commit used here; its later versions were not tried.

## Files

| File | What it is |
|---|---|
| `app/hello/` | Banner on the console, LED toggle. Shows that the SoC files, device files, patches and board files build and boot |
| `soc/ti/cc13x4_cc26x4/` | SoC wrapper: Kconfig files, CMake, `soc.yml` and two headers that let the pull request's SoC files be used from outside the Zephyr tree |
| `boards/ti/lp_em_cc1354p10_1/` | `_bench.conf`, `_bench.overlay`: Kconfig and devicetree settings merged into every build for this board (GPIO, serial console) |
| `dts/arm/ti/cc13x4_cc26x4_periph_base.dtsi`, `dts/bindings/` | Devicetree nodes the pull request's files leave out (pin control, the first GPIO port, UART0) and one binding |
| `hal/CMakeLists.txt`, `hal/subg_clockp_zephyr.c` | Builds TI's driverlib, Power driver and OS layer for this chip; a clock layer that fits the room TI's drivers reserve for it |
| `CMakeLists.txt`, `zephyr/module.yml` | The Zephyr module that holds the above |
| `patches/` | Two small patches to `power.c` of the pull request; each says at its top what it changes and why. `build.sh` applies them to a copy, never to the files under `third-party/` |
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

It reaches only github.com (and the GitHub hosts that serve archives) and the Python package index. It downloads about 450 MB and the folder ends near 3.3 GB: the Zephyr v4.5.0 source archive, the Zephyr SDK 1.0.1 release files, source archives of seven Zephyr modules (it fetches all the modules the later pieces need, not only the three `hello` uses), a second `hal_ti` archive, a partial clone of TI's SDK at the tag above, and the Python packages. What it checks: the Zephyr archive against a sha256 written in the script, the SDK archives against the release's checksum file, the TI SDK checkout's commit id by its first 12 characters, and for `hal_ti` only that the archive's top folder carries the expected commit id. The module and `hal_ti` archives are not checked against a checksum. The Python packages are pinned to the versions the author's build used.

Run history: earlier versions of the script (before the pins and the Zephyr checksum were added) were run four times, the last on 2026-12-21 under WSL with git 2.25.1. The version in this folder was run once, on 2026-12-21, from a copy of this folder, into a new folder, under WSL with git 2.25.1: it finished, the downloaded Zephyr archive passed its checksum (it is byte for byte the archive the author's workspace was made from, downloaded on 2026-12-05), and the installed Python packages were exactly the pinned list. The fetched Zephyr tree, the seven modules, the device files and `hal_ti` equalled the author's hand-made workspace (no file differs), and `hello` built from the fetched folder with this folder's files to the same image as the author's workspace builds: `zephyr.hex` and `zephyr.bin` equal, FLASH 19,872 bytes, RAM 4,856. The Zephyr SDK was not compared. The script has been run only on this one machine, so the checksum and the pins are not yet confirmed by a second run or another machine.

Device files: `tools/make-hal-overlay.sh`, run with `SUBG_SIMPLELINK_SDK` set to an SDK 8.30.01.01 tree, copies them and refuses if the target exists. It removes `driverlib/bin` (prebuilt libraries; the build compiles driverlib from source). It copies the SDK's licence text from the top of the SDK tree when that file is there; run from `fetch-inputs.sh` it is not there (that script checks out only the device folder), and each device file carries its own notice.

About the pull request: #116784 was opened from a personal fork; its files carry Texas Instruments' copyright. It is an open pull request, not a TI release. Its branch has been rewritten since the commit used here, and that commit is no longer one of its commits; the files the build reads are therefore kept here, unchanged, and `SOURCE.md` gives the commit, each file's blob id and the five files left out. Using another copy of them: set `TI_PR_116784_SRC` to a folder that holds them with their Zephyr paths.

## Building

```
./build.sh hello --pristine
```

The first argument is a folder under `app/` or the path of any application folder. The image is `$SUBG_ZEPHYR_BUILD/<name>/zephyr/zephyr.hex`; `<name>` is `zephyr-<app>-<board>` unless `--out <name>` gives another. The script's header lists the other options. It builds from the pull request's files in a copy (`$SUBG_ZEPHYR_BUILD/ti-pr-116784-patched`) with the patches applied, runs CMake with that copy as board and devicetree root and this folder as an extra Zephyr module, and merges the board's `_bench` files. With `--pristine` it deletes the build folder `$SUBG_ZEPHYR_BUILD/<name>`, and it remakes the patched copy whenever a file or patch has changed; it deletes nothing else. `hello` builds to FLASH 19,872 bytes and RAM 4,856 bytes (as the build reports them). The image holds main flash only, plus a flat `zephyr.bin` beside the hex.

## Flashing, and what an image writes

There is no flash script. Images were written over the kit's XDS110 probe with TI's UniFlash command-line tool (`dslite`). `west flash` was not tried; the pull request's `board.cmake` names a J-Link runner.

**The image leaves the CCFG alone.** It has nothing at 0x50000000, where the CCFG is. A chip it is written to keeps the CCFG it has, the serial bootloader setting included, provided the flash tool erases only what it writes. Use the tool's setting that erases only the sectors being written (UniFlash calls it "Necessary Sectors Only"). Do not erase the whole chip: that was not tried here and should be expected to clear the CCFG. Before the first write, read the chip's main flash and its CCFG to files and keep them. TI's SDK `startup_files/ccfg.c` says in a comment that the ROM boot loader is called when the CCFG's image-valid field does not hold a valid vector table address, so a chip with a blank CCFG should not be expected to start this image; that was not tried here either.

The one write that was checked: `hello`, 2026-12-21, one kit whose CCFG had been written by a FreeRTOS image built with TI's SDK (low-frequency crystal). The file written was `zephyr.hex`, 56,002 bytes, main flash 0x0 to 0x4D9F, from a folder made by an earlier version of the fetch script; it is byte for byte what the author's workspace builds.

| Step | What was seen |
|---|---|
| The CCFG (2 kB at 0x50000000) read twice before the write | the two reads equal |
| Write with `dslite` 9.7.2: `dslite.bat --config=<ccxml> -f -v zephyr.hex`, without `-b Erase` (that option asks for an erase action before loading); erase setting "Necessary Sectors Only (Retain untouched content within sector)" | verification passed |
| The CCFG read back after the write | equal, byte for byte, to the copy from before |
| Start after a pin reset, console on the probe's UART at 115200 | 3 of 3: `*** Booting Zephyr OS build 4.5.0 ***`, then `Hello World! lp_em_cc1354p10_1/cc1354p10` |
| Start after a cold power cycle | not tested |
| The LED | not looked at |

The image that had been on the kit was put back afterwards the same way; its CCFG was again equal to the first copy. The command needs a target configuration file (`.ccxml`) for the kit and its probe, which UniFlash makes; none is in this folder.

## Results

**Every radio result the author has was measured with an image that carried the CCFG, not with the default image this piece builds.** None of those results is in this piece. If later pieces are taken, each will say so at the top of its Results, and what can be rerun with the default image will be rerun.

The rows in `RESULTS-ROWS.csv` are the author's own, from one kit, read from the serial console; none was repeated on the lab's bench, and the console log is not kept here. They are in the lab's results columns but not in `data/results/`.

| What was run | Result |
|---|---|
| `hello`, default image (no CCFG), written as under Flashing: CCFG unchanged after the write | read back equal |
| The same, started after a pin reset | 3 of 3 printed the banner and the hello line |
| `hello` built with the CCFG (by an earlier version of this folder; this piece cannot build it): banner and line on the UART after reset, and the LED toggling | seen on two resets |

## Licences

Source files in this folder are Apache-2.0, like Zephyr, unless the file says otherwise; the text is in `LICENSE`. Each source file carries its own SPDX line and a copyright line; files that started from an upstream file keep that author's line (`hal/subg_clockp_zephyr.c`, `dts/arm/ti/cc13x4_cc26x4_periph_base.dtsi`, the `_bench.overlay` and `soc/ti/cc13x4_cc26x4/CMakeLists.txt`).

- The files under `third-party/zephyr-pr-116784/files`, at the top of this repository, are Texas Instruments' files from Zephyr pull request #116784, Apache-2.0, kept unchanged with their own copyright and SPDX lines (two small board description files carry neither); `SOURCE.md` beside them (with `LICENSE`) says where they come from. This folder's author did not write them.
- The two files under `patches/` change a file of that pull request, which is Texas Instruments' and Apache-2.0; each patch names that at its top and is offered under the same licence.
- The build uses TI's RF driver from `hal_ti` and device files from TI's SDK. None of them is in this folder; their own licences apply to them.

| File here | Started from | Changed |
|---|---|---|
| `soc/ti/cc13x4_cc26x4/CMakeLists.txt` | `soc/ti/simplelink/cc13x4_cc26x4/CMakeLists.txt` of the pull request | Paths into the patched copy; `power.c` always compiled; `ccfg.c` and `ccfg.ld` left out |
| `hal/subg_clockp_zephyr.c` | parts of `kernel/zephyr/dpl/ClockP_zephyr.c` of `hal_ti` | Object size, a 10 us tick, a wrapper for the semaphore timeout |
| `dts/arm/ti/cc13x4_cc26x4_periph_base.dtsi` | parts of Zephyr's `dts/arm/ti/cc13xx_cc26xx.dtsi` | Register addresses and interrupts of this family |
| `boards/ti/lp_em_cc1354p10_1/lp_em_cc1354p10_1_bench.overlay` | parts of `boards/ti/common/launchxl.dtsi` | Pins of this kit |

## Credit

By rupolom. Built with AI assistance (Claude Fable 5.2 from Anthropic); noted for anyone who builds on this later.
