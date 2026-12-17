#!/bin/bash
# Sensor-fusion benchmark for the LP-MSPM0G3507 (Cortex-M0+, no FPU, 80 MHz). BUILD ONLY: never touches a probe.
#   boards/mspm0g3507/build.sh <Os|O2|O3> [normal-sqrt]      output: ports/sensor-fusion-bench/out-work/mspm0g3507-<opt>/
# Needs the MSPM0 SDK, TI Arm Clang and SysConfig 1.28.0 (found by tools/frl/toolpath.py). SPDX-License-Identifier: BSD-3-Clause
HERE="$(cd "$(dirname "$0")" && pwd)"
BOARD=mspm0g3507; SDKKIND=mspm0_sdk; SYSCFG_FILE=fusion.syscfg
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
STARTUP=ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c
. "$HERE/../msp_common.sh"
