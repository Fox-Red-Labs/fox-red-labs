# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# Thread node diagnostics (CONFIG_SUBG_DIAG, see Kconfig).
if(CONFIG_SUBG_DIAG)
  zephyr_library_named(subsys__subg_diag)
  zephyr_include_directories(.)
  zephyr_library_sources(subg_diag.c)
  zephyr_library_sources_ifdef(CONFIG_SUBG_DIAG_SHELL subg_diag_shell.c)
endif()
