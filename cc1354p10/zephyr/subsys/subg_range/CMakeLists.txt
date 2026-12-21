# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# Range test over Thread (CONFIG_SUBG_RANGE, see Kconfig).
if(CONFIG_SUBG_RANGE)
  zephyr_library_named(subsys__subg_range)
  zephyr_include_directories(.)
  zephyr_library_sources(subg_range.c)
  zephyr_library_sources_ifdef(CONFIG_SUBG_RANGE_SHELL subg_range_shell.c)
endif()
