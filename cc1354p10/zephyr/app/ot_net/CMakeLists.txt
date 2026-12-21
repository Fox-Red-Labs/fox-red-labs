# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# OpenThread on Zephyr's network stack (NET_L2_OPENTHREAD) through the Zephyr
# ieee802154 driver drivers/ieee802154/ieee802154_cc13x4_subg.c. This is the shape
# Matter's Zephyr layer needs. The band settings are in s1g_band.cmake beside this file.
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(cc13x4_ot_net)
target_sources(app PRIVATE src/main.c)

# S1G band settings for the OpenThread core; not for the 2.4 GHz variant
# (2g4.conf and 2g4.overlay), which runs on OpenThread's own 2.4 GHz defaults.
if(NOT CONFIG_IEEE802154_CC13X4_2G4)
  include(${CMAKE_CURRENT_LIST_DIR}/s1g_band.cmake)
endif()
include(${CMAKE_CURRENT_LIST_DIR}/../../drivers/ieee802154/ot_utils.cmake)
