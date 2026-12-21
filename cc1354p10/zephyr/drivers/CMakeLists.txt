# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# Drivers for CC13x4/CC26x4 where the in-tree ti,cc13xx-cc26xx-* driver does not fit.

# Device files a driver needs, added to the HAL library (hal/CMakeLists.txt), per driver,
# as the cc13x2 list in hal_ti does. vims.c (no ROM copy here) is needed by the flash
# driver; with CONFIG_PM the HAL build has it already.
if(CONFIG_HAS_CC13X4_CC26X4_SDK)
  set(dev $ENV{CC13X4_HAL}/source/ti/devices/cc13x4_cc26x4)
  if(CONFIG_SOC_FLASH_CC13X4_CC26X4 AND NOT CONFIG_PM)
    target_sources(hal_cc13x4 PRIVATE ${dev}/driverlib/vims.c)
  endif()
  if(CONFIG_SOC_FLASH_CC13X4_CC26X4)
    target_sources(hal_cc13x4 PRIVATE ${dev}/driverlib/flash.c)
  endif()
  if(CONFIG_ENTROPY_CC13XX_CC26XX_RNG)
    target_sources(hal_cc13x4 PRIVATE ${dev}/driverlib/trng.c)
  endif()
  # RF core: TI's RF driver, the doorbell helpers and the CPE patch.
  if(CONFIG_SUBG_PHY_CC13X4)
    target_sources(hal_cc13x4 PRIVATE
      $ENV{HAL_TI_LPF2}/source/ti/drivers/rf/RFCC26X2_multiMode.c
      ${dev}/driverlib/rfc.c
      ${dev}/rf_patches/rf_patch_cpe_multi_protocol.c
      )
  endif()
endif()

if(CONFIG_SOC_FLASH_CC13X4_CC26X4)
  zephyr_library_named(drivers__flash_cc13x4)
  # flash_priv.h (SOC_NV_FLASH_CHILD_NODE) is private to Zephyr's flash drivers.
  zephyr_library_include_directories(${ZEPHYR_BASE}/drivers/flash)
  zephyr_library_sources(flash/soc_flash_cc13x4_cc26x4.c)
endif()

if(CONFIG_WDT_CC13X4_CC26X4)
  zephyr_library_named(drivers__wdt_cc13x4)
  zephyr_library_sources(watchdog/wdt_cc13x4_cc26x4.c)
endif()

if(CONFIG_SUBG_PHY_CC13X4)
  zephyr_library_named(drivers__subg_phy_cc13x4)
  zephyr_include_directories(ieee802154)
  zephyr_library_sources(
    ieee802154/subg_phy_cc13x4.c
    ieee802154/syscfg/ti_radio_config.c
    )
  zephyr_library_sources_ifdef(CONFIG_BOARD_LP_EM_CC1354P10_1 ieee802154/board_antenna_lp_em_cc1354p10_1.c)
  zephyr_library_sources_ifdef(CONFIG_IEEE802154_CC13X4_SUBG ieee802154/ieee802154_cc13x4_subg.c)
  # 2.4 GHz driver; its option selects SUBG_PHY_CC13X4 for the RF driver, CPE patch and
  # antenna switch it shares with the S1G side.
  zephyr_library_sources_ifdef(CONFIG_IEEE802154_CC13X4_2G4 ieee802154/ieee802154_cc13x4_2g4.c)
endif()

if(CONFIG_UART_CC13X4_FIFO)
  zephyr_library_named(drivers__uart_cc13x4_fifo)
  zephyr_library_sources(serial/uart_cc13x4_fifo.c)
endif()

if(CONFIG_SUBG_OT_AES_FAST)
  zephyr_library_named(drivers__subg_ot_aes)
  zephyr_include_directories(ieee802154)
  zephyr_library_sources(ieee802154/subg_ot_aes.c)
  zephyr_library_link_libraries(mbedTLS)
  # Route three functions of Zephyr's OpenThread crypto platform through subg_ot_aes.c
  # without changing that file.
  zephyr_ld_options(
    -Wl,--wrap=otPlatCryptoImportKey
    -Wl,--wrap=otPlatCryptoDestroyKey
    -Wl,--wrap=otPlatCryptoAesEncrypt
    )
endif()

if(CONFIG_SPI_CC13X4_CC26X4)
  zephyr_library_named(drivers__spi_cc13x4)
  # spi_context.h and spi_rtio.h are private to Zephyr's SPI drivers.
  zephyr_library_include_directories(${ZEPHYR_BASE}/drivers/spi)
  zephyr_library_sources(
    spi/spi_cc13x4_cc26x4.c
    # driverlib's SPI functions: not in the list hal/CMakeLists.txt builds.
    $ENV{CC13X4_HAL}/source/ti/devices/cc13x4_cc26x4/driverlib/spi.c
    )
endif()

if(CONFIG_GPIO_CC13X4_CC26X4_HI)
  zephyr_library_named(drivers__gpio_cc13x4_hi)
  zephyr_library_sources(gpio/gpio_cc13x4_cc26x4_hi.c)
endif()
