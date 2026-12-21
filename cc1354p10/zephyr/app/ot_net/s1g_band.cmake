# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# S1G band settings for the OpenThread core: channel page 23, channels 0 to 24 at
# 903 + n MHz. The channel mask leaves out eight of them (5, 8 to 10, 13, 16 to 18) as a
# guard around the Z-Wave frequencies. The values are those of the OpenThread
# configuration published with radio_subg.c, so that both builds share a network.
zephyr_compile_definitions(
  OPENTHREAD_CONFIG_RADIO_2P4GHZ_OQPSK_SUPPORT=0
  OPENTHREAD_CONFIG_RADIO_915MHZ_OQPSK_SUPPORT=0
  OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_SUPPORT=1
  OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_CHANNEL_PAGE=23
  OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_CHANNEL_MIN=0
  OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_CHANNEL_MAX=24
  OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_CHANNEL_MASK=0x1f8d8dfU
  OPENTHREAD_CONFIG_DEFAULT_CHANNEL=3
  # Software energy scan, for a radio that reports no energy-scan capability. Zephyr's
  # port has no Kconfig option for it. Kept so the definitions equal those used with
  # radio_subg.c; the driver in this folder reports the capability itself.
  OPENTHREAD_CONFIG_MAC_SOFTWARE_ENERGY_SCAN_ENABLE=1
)
