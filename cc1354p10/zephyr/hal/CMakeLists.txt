# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# cc13x4 HAL for Zephyr, built from two places on disk (nothing vendored in this repo):
#   CC13X4_HAL   device files (driverlib, inc, cmsis, rf_patches, startup_files, rom) copied from the
#                SimpleLink SDK 8.30.01.01 by tools/make-hal-overlay.sh
#   HAL_TI_LPF2  hal_ti master's simplelink_lpf2 tree (SDK 8.33 drivers that know
#                DeviceFamily_CC13X4, and the DPL for Zephyr)
# The hal_ti module pinned by Zephyr v4.5.0 is not used.

if(CONFIG_HAS_CC13X4_CC26X4_SDK)
  foreach(v CC13X4_HAL HAL_TI_LPF2)
    if(NOT DEFINED ENV{${v}})
      message(FATAL_ERROR "${v} is not set (use build.sh)")
    endif()
  endforeach()
  set(dev $ENV{CC13X4_HAL}/source/ti/devices/cc13x4_cc26x4)
  set(lpf2 $ENV{HAL_TI_LPF2})

  zephyr_compile_definitions(DeviceFamily_CC13X4)
  zephyr_include_directories(
    $ENV{CC13X4_HAL}/source
    ${dev}
    ${lpf2}
    ${lpf2}/source
    )

  zephyr_library_named(hal_cc13x4)
  zephyr_library_sources(
    ${dev}/driverlib/setup.c
    ${dev}/driverlib/chipinfo.c
    ${dev}/driverlib/aux_sysif.c
    ${dev}/driverlib/prcm.c
    ${dev}/driverlib/osc.c
    ${dev}/driverlib/cpu.c
    ${dev}/driverlib/sys_ctrl.c
    # No ROM versions on this family in SDK 8.30 (rom.h maps these to NOROM_*), so ROM
    # entry points are not enough: the in-tree UART, GPIO, pinctrl and RTC timer
    # drivers, setup.c and the Power driver need these from source.
    ${dev}/driverlib/setup_rom.c
    ${dev}/driverlib/ddi.c
    ${dev}/driverlib/interrupt.c
    ${dev}/driverlib/ioc.c
    ${dev}/driverlib/uart.c
    ${dev}/driverlib/aon_rtc.c
    ${dev}/driverlib/aon_event.c
    ${dev}/driverlib/aon_batmon.c

    ${lpf2}/source/ti/drivers/power/PowerCC26X2.c
    ${lpf2}/source/ti/drivers/power/PowerCC26X2_helpers.c
    ${lpf2}/source/ti/drivers/power/PowerCC26X2_calibrateRCOSC.c
    ${lpf2}/source/ti/drivers/power/PowerCC26X2_calibrateRCOSC_helpers.c
    ${lpf2}/source/ti/drivers/utils/List.c

    ${CMAKE_CURRENT_LIST_DIR}/subg_clockp_zephyr.c   # replaces hal_ti's ClockP_zephyr.c: 68-byte object, 10 us tick
    ${lpf2}/kernel/zephyr/dpl/HwiP_zephyr.c
    ${lpf2}/kernel/zephyr/dpl/SemaphoreP_zephyr.c
    ${lpf2}/kernel/zephyr/dpl/SwiP_zephyr.c
    ${lpf2}/kernel/zephyr/dpl/QueueP_zephyr.c
    )
  # SemaphoreP_pend() in hal_ti (at 5e2cb42) passes its timeout to the kernel as kernel ticks; TI's
  # callers count in ClockP ticks (10 us). Scaled in subg_clockp_zephyr.c.
  zephyr_ld_options(-Wl,--wrap=SemaphoreP_pend)

  # vims.c (no ROM copy here) is needed by pm_state_set() in TI's power.c. Device files
  # that only one driver needs are added to this library where that driver is built.
  zephyr_library_sources_ifdef(CONFIG_PM ${dev}/driverlib/vims.c)

  # hal_ti master's HwiP_zephyr.c builds HwiP_construct() and friends only for
  # CONFIG_SOC_SERIES_CC13X2_CC26X2 / CC13X2X7_CC26X2X7, not for this
  # series. The code it guards uses only interrupt names this family also has, so turn it
  # on for that one file instead of editing hal_ti.
  set_source_files_properties(${lpf2}/kernel/zephyr/dpl/HwiP_zephyr.c
    PROPERTIES COMPILE_DEFINITIONS CONFIG_SOC_SERIES_CC13X2X7_CC26X2X7=1)
endif()
