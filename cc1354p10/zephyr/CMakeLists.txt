# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# CMake entry of the subg-cc13x4 module (zephyr/module.yml).
add_subdirectory(hal)
add_subdirectory(drivers)
add_subdirectory(subsys/subg_join)
add_subdirectory(subsys/subg_range)
add_subdirectory(subsys/subg_diag)

# Headers CHIP's Zephyr platform (matter-v1.5-ti-1.1) expects under names Zephyr 4.5 no
# longer has. Here and not in the app: CHIP's module copies Zephyr's include paths while
# modules are loaded, before an app's own CMake lines run.
if(CONFIG_CHIP)
  zephyr_include_directories(compat/chip)
endif()
