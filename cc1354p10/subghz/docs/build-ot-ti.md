# Building ot-ti from the command line

How the tools for `build-ot-ti.sh` were set up: a command-line toolchain in Ubuntu 20.04 under WSL2, installed by hand in the user's home folder, without Code Composer Studio.

## What is installed

| Tool | Version | Where | Source |
|---|---|---|---|
| ot-ti | release `thread-v1.4-ti-2.1`, with submodules | `~/ot-ti` (about 6 GB) | github.com/TexasInstruments/ot-ti |
| Arm GNU toolchain | 12.2.rel1 (the version ot-ti's bootstrap installs) | `~/opt/arm-gnu-toolchain-12.2.rel1-x86_64-arm-none-eabi` | developer.arm.com, SHA-256 checked |
| SysConfig | 1.27.0 (the version `script/build` looks for) | `~/ti/sysconfig_1.27.0` | dr-download.ti.com, installer run with `--mode unattended --prefix` |
| CMake | 3.28.6 | `~/opt/bin/cmake` | Kitware GitHub release |
| Ninja | 1.12.1 | `~/opt/bin/ninja` | ninja-build GitHub release |

`script/build` in ot-ti defaults to an older GCC path. `build-ot-ti.sh` passes `GCC_ARMCOMPILER` for 12.2 instead.

## Flashing

The kits were flashed over their onboard XDS110 probe with the command line of UniFlash 9.7.2:

```
dslite --config=<target configuration for the kit>.ccxml -f -v -r 0 <image>.hex
```

`-b Erase` was added when the stack on the kit changed, so old network settings did not carry over. The target configuration file was one made by UniFlash for the CC1354P10 with the XDS110 probe, one per kit so each names its probe's serial number. The command line and Spinel consoles of the images run at 921600 baud on the probe's application serial port. The exception is the `--subg-dmm` image: as built by default it has Bluetooth LE HCI on that port and Spinel on header pins 39 and 40, and only with `SUBG_DMM_SPINEL_ON_USB=1` is Spinel on the USB port (HCI then moves to the pins). Any tool that writes an Intel hex file to the CC1354P10 will do.

## Things to know

- `./script/bootstrap` calls `sudo apt` and installs to `/opt`. The table above covers the same steps by hand.
- The build also writes `*.bin` files of about 1.3 GB each. They span flash at 0x0 up to CCFG at 0x50000000. Flash the `.hex` or `.out` (ELF) instead; the script deletes the `.bin` files.
- `LP_EM_CC1354P10_6` is accepted by `script/build`, but it is not in the `TI_SIMPLELINK_BOARD-STRINGS` list of ot-ti's CMake files at this release. The cache value was still set and the build worked.
- Linker warnings like "`_write` is not implemented" come from newlib stubs and are harmless.

## Build

    bash build-ot-ti.sh                           # ot-ti's 2.4 GHz images, with the patches applied
    bash build-ot-ti.sh --subg LP_EM_CC1354P10_1  # Sub-1 GHz images

The script first applies the five patch files in `ot-ti-subg/` to the ot-ti checkout if they are not there yet, in every mode. The README of this folder says what each one changes.
