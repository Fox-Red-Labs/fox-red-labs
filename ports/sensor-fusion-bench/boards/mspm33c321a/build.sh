#!/bin/bash
# Sensor-fusion benchmark for the LP-MSPM33C321A (Cortex-M33 with FPU, 160 MHz). BUILD ONLY: never touches a probe.
#   boards/mspm33c321a/build.sh <Os|O2|O3> [normal-sqrt]     output: ports/sensor-fusion-bench/out-work/mspm33c321a-<opt>/
# Needs the MSPM33 SDK, TI Arm Clang and SysConfig 1.28.0 (found by tools/frl/toolpath.py). SPDX-License-Identifier: BSD-3-Clause
HERE="$(cd "$(dirname "$0")" && pwd)"
BOARD=mspm33c321a; SDKKIND=mspm33_sdk; SYSCFG_FILE=fusion.syscfg
ARCH="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16"
STARTUP=ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c
. "$HERE/../msp_common.sh"
