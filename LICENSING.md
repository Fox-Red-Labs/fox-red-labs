# Licensing

Fox Red Labs: code under BSD-3-Clause, written content under CC BY 4.0, brand all rights reserved.

## 1. Code (every source file, script, configuration and data file not covered by 2, 3 or 5)

BSD-3-Clause. The text is in `LICENSE`. Copyright (c) 2026, Fox Red Labs. Portions copyright (c) Texas Instruments Incorporated and other third parties (see `NOTICE`).

## 2. Written content (README files, docs/, the site's text, logs and guides written by Fox Red Labs)

Licensed under the Creative Commons Attribution 4.0 International License (CC BY 4.0),
https://creativecommons.org/licenses/by/4.0/ (full text in `LICENSES/CC-BY-4.0.txt`). Attribute as "Fox Red Labs" with a link to
the source page. Measured numbers are facts and carry no license; the write-up around them
does.

## 3. Brand

The Fox Red Labs name, the fox mark and the logo files under brand/ are not licensed. All
rights reserved. Do not use them to suggest endorsement.

## 4. Third-party files

Files from other projects keep their own licenses, listed in NOTICE and in the LICENSE file
inside each of those folders. Where a third-party license is stricter than BSD-3-Clause, that
folder's license governs that folder (see the exceptions below).

## 5. Exceptions: families whose license differs from BSD-3-Clause

These are not covered by section 1. Each folder holds its own license text.

- ports/doom/: GPL-2.0 (the Doom port; ports/doom/LICENSE).
- ports/bitnetmcu/ and third-party/bitnetmcu/: GPL-3.0.
- ports/grblhal/ and third-party/grblhal-core/: GPL-3.0 (grblHAL; third-party/grblhal-core/COPYING).
- ports/wolfssl-mspm33/ and third-party/wolfssl/: GPL-3.0-or-later (wolfSSL; third-party/wolfssl/COPYING and
  LICENSING). wolfSSL Inc. also sells a commercial license.
- ports/openocd-cc23xx/: GPL-2.0-or-later (the OpenOCD flash driver).
- am62l-evm/linux/cpu1_start/ and am62l-evm/rpmsg/: the Linux kernel module sources are GPL-2.0.
- ports/esphome-ti/: GPLv3 for the ESPHome runtime the shim sources compile into; see
  ports/esphome-ti/LICENSE.
- cc1354p10/zephyr/ and third-party/zephyr-pr-116784/: Apache-2.0 (a Zephyr module by rupolom, and the
  Texas Instruments files of Zephyr pull request 116784 it builds on; LICENSE in each folder).
  Four files under cc1354p10/zephyr/drivers/ieee802154/ are Texas Instruments' and carry its
  BSD-3-Clause terms, not Apache-2.0: subg_phy_cc13x4.c, subg_phy_cc13x4.h, and syscfg/ti_radio_config.c
  and ti_radio_config.h (generated; the text is in syscfg/LICENSE-TI-BSD-3-Clause.txt). A fifth,
  board_antenna_lp_em_cc1354p10_1.c, has parts under each license (the folder's README says which).
- cc1354p10/subghz/matter/platform/: Apache-2.0 (a Sub-1 GHz layer for TI's Matter release by rupolom; its patches
  and scripts quote lines of the Matter SDK; LICENSE and NOTICE in the folder). The two scripts one folder up are
  BSD-3-Clause.
- third-party/arduino/ArduinoCore-API: LGPL-2.1.
- Four files under the TI Limited License, for use only with TI devices, not BSD-3-Clause:
  cc35x1/matter/thermostat/csi/ti/feature_extract.c and feature_extract.h,
  cc2340r5/zigbee/onoff_light/dmm/rcl_stub_dmm.c and cc2340r5/zigbee-alarm/dmm/rcl_stub_dmm.c
  (LICENSE-TI-LIMITED.txt in each folder).
- ports/microwakeword/models/hey_sparky.tflite and hey_sparky.json: non-commercial, personal use
  only (ports/microwakeword/models/LICENSE). A firmware image that embeds the model carries
  the same limit.

## Hardware safety

Hardware safety: this repository contains programs that erase and rewrite a microcontroller's
flash memory and scripts that drive debug probes. They are provided as is, for development
boards, with no warranty; read each folder's README before running anything on a board.
