# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# Thread join at boot, no stored dataset (CONFIG_SUBG_JOIN, see Kconfig and join.conf).
if(CONFIG_SUBG_JOIN)
  zephyr_library_named(subsys__subg_join)
  zephyr_library_sources(subg_join.c)
endif()
