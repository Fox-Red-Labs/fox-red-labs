# Files of Zephyr pull request 116784, unchanged

The files under `files/` are upstream files, kept unchanged. They are 22 of the 27 files that
pull request 116784 of the Zephyr project (`zephyrproject-rtos/zephyr`, "Add board support
for Texas Instruments LP_EM_CC1354P10 launchpad and device support for cc13x4_cc26x4 family
of devices") added or changed at its commit `846c959063bf`, with the paths they have in the
Zephyr tree. They add the CC13x4/CC26x4 SoC series and the `lp_em_cc1354p10_1` board to
Zephyr, which v4.5.0 does not have.

- Fetched on 2026-12-12, one file at a time, from the pull request's source branch, whose
  head was that commit. Fetched again on 2026-12-20 from
  `https://raw.githubusercontent.com/zephyrproject-rtos/zephyr/846c959063bf/<path>`: the
  same content.
- Each file here was checked against the git blob id the pull request listed for it; the
  table gives the first 12 characters. `git hash-object --no-filters <file>` prints the id.
- Licence: Apache-2.0, the Zephyr project's licence; the text is in `LICENSE` beside
  this note. The files carry "Copyright (c) 2026 Texas Instruments" (some with
  "Incorporated") and an SPDX line, except `board.yml` and `lp_em_cc1354p10_1.yaml`, which
  carry neither and came in the same commit.
- Nothing here is edited. Used by the Zephyr module for the CC1354P10, `cc1354p10/zephyr/`:
  its `build.sh` copies the files to its
  build folder and applies the two patches in its `patches/` folder to the copy; each patch
  says at its top what it changes and why. A third patch comes with the radio piece.

Why they are kept here: the pull request was open and not merged on 2026-12-21, and it had
been force-pushed on 2026-12-15 and 2026-12-21, so commit `846c959063bf` was no longer one
of its commits. Everything in that module was built, and its results were measured, with
these files. The pull request's later versions were not tried.

## The 22 files

| Path under `files/` | Blob id (first 12) |
|---|---|
| `boards/ti/lp_em_cc1354p10_1/Kconfig.lp_em_cc1354p10_1` | `c25c65c2e09c` |
| `boards/ti/lp_em_cc1354p10_1/board.cmake` | `da42673774fb` |
| `boards/ti/lp_em_cc1354p10_1/board.yml` | `0801b5896e8e` |
| `boards/ti/lp_em_cc1354p10_1/boosterpack_connector.dtsi` | `673c5aa4c2aa` |
| `boards/ti/lp_em_cc1354p10_1/lp_em_cc1354p10_1.dts` | `308a8b2b1a3a` |
| `boards/ti/lp_em_cc1354p10_1/lp_em_cc1354p10_1.yaml` | `8f7de9e6747c` |
| `boards/ti/lp_em_cc1354p10_1/lp_em_cc1354p10_1_defconfig` | `5361a9827e5d` |
| `dts/arm/ti/cc1354p10.dtsi` | `cb3c9b2d6591` |
| `dts/arm/ti/cc13x4_cc26x4.dtsi` | `96f398cc7a4c` |
| `dts/bindings/misc/ti,cc13x4-cc26x4-idau.yaml` | `ebc613077472` |
| `dts/bindings/misc/ti,cc13x4-cc26x4-sram-config.yaml` | `5755296ec007` |
| `soc/ti/simplelink/cc13x4_cc26x4/CMakeLists.txt` | `ae8bf5a951d0` |
| `soc/ti/simplelink/cc13x4_cc26x4/Kconfig` | `84ab43f13fe7` |
| `soc/ti/simplelink/cc13x4_cc26x4/Kconfig.defconfig` | `3020f6adda0b` |
| `soc/ti/simplelink/cc13x4_cc26x4/Kconfig.soc` | `297f5edcf6d5` |
| `soc/ti/simplelink/cc13x4_cc26x4/ccfg.c` | `3fec98348090` |
| `soc/ti/simplelink/cc13x4_cc26x4/ccfg.ld` | `0c199c8b0b29` |
| `soc/ti/simplelink/cc13x4_cc26x4/pinctrl_soc.h` | `8dde7b4a765b` |
| `soc/ti/simplelink/cc13x4_cc26x4/power.c` | `d6571824f892` |
| `soc/ti/simplelink/cc13x4_cc26x4/poweroff.c` | `819ee9e96a5e` |
| `soc/ti/simplelink/cc13x4_cc26x4/soc.c` | `089770cf9391` |
| `soc/ti/simplelink/cc13x4_cc26x4/soc.h` | `75f4c276184a` |

## The five files of the pull request that are not here

The build reads none of them.

| Path in the pull request | Added or changed | Blob id (first 12) | Why it is not needed |
|---|---|---|---|
| `boards/ti/lp_em_cc1354p10_1/doc/img/lp_em_cc1354p10.webp` | added | `8d7f3349aaa2` | the board page's picture |
| `boards/ti/lp_em_cc1354p10_1/doc/index.rst` | added | `0de4e6d039af` | the board's documentation page |
| `modules/Kconfig.simplelink` | changed | `a4f7c634a5bf` | adds the option `HAS_CC13X4_CC26X4_SDK`; `soc/ti/cc13x4_cc26x4/Kconfig` in `cc1354p10/zephyr/` defines it instead |
| `soc/ti/simplelink/soc.yml` | changed | `72e0735f10d6` | adds the series to the SoC list; `soc/ti/cc13x4_cc26x4/soc.yml` in `cc1354p10/zephyr/` does that instead |
| `west.yml` | changed | `d28b93423429` | Zephyr's module list; the build in `cc1354p10/zephyr/` does not use west |
