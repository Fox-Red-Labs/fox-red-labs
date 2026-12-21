# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# For an app that uses ieee802154_cc13x4_subg.c with OpenThread at Thread 1.2 or later:
# include this file after find_package(Zephyr). The driver calls OpenThread's mac_frame
# helpers (examples/platforms/utils). Zephyr v4.5.0 builds that library with Zephyr's
# compiler flags only for the RAM settings store or a vendor radio file, so do here what
# modules/openthread/CMakeLists.txt does in those two cases, and put the libraries after
# the driver in link order.
if(CONFIG_IEEE802154_CC13X4_SUBG AND CONFIG_NET_L2_OPENTHREAD
   AND NOT CONFIG_OPENTHREAD_THREAD_VERSION_1_1)
  if(NOT (CONFIG_OPENTHREAD_SETTINGS_RAM OR CONFIG_OPENTHREAD_RADIO_VENDOR_IMPLEMENTATION))
    target_compile_options(openthread-platform-utils PRIVATE
      $<TARGET_PROPERTY:zephyr_interface,INTERFACE_COMPILE_OPTIONS>
      $<TARGET_PROPERTY:compiler,no_builtin>)
    add_dependencies(openthread-platform-utils syscall_list_h_target)
    if(CONFIG_PICOLIBC OR CONFIG_MINIMAL_LIBCPP)
      target_compile_options(openthread-platform-utils PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>)
    endif()
  endif()
  if(CONFIG_OPENTHREAD_FTD)
    zephyr_link_libraries(openthread-platform-utils-static openthread-ftd)
  else()
    zephyr_link_libraries(openthread-platform-utils-static openthread-mtd)
  endif()
endif()
