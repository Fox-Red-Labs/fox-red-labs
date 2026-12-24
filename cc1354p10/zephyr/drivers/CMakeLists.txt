# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# The S1G PHY core of the CC13x4 (CONFIG_SUBG_PHY_CC13X4).

if(CONFIG_SUBG_PHY_CC13X4)
  # Added to the HAL library (hal/CMakeLists.txt): TI's RF driver, the doorbell helpers and
  # the CPE patch.
  set(dev $ENV{CC13X4_HAL}/source/ti/devices/cc13x4_cc26x4)
  target_sources(hal_cc13x4 PRIVATE
    $ENV{HAL_TI_LPF2}/source/ti/drivers/rf/RFCC26X2_multiMode.c
    ${dev}/driverlib/rfc.c
    ${dev}/rf_patches/rf_patch_cpe_multi_protocol.c
    )

  zephyr_library_named(drivers__subg_phy_cc13x4)
  zephyr_include_directories(ieee802154)
  zephyr_library_sources(
    ieee802154/subg_phy_cc13x4.c
    ieee802154/syscfg/ti_radio_config.c
    )
  zephyr_library_sources_ifdef(CONFIG_BOARD_LP_EM_CC1354P10_1 ieee802154/board_antenna_lp_em_cc1354p10_1.c)
endif()
