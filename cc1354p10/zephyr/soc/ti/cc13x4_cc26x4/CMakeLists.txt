# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026 Texas Instruments
# Copyright (c) 2026, rupolom
# Out-of-tree build of the SoC files of TI's zephyr PR #116784, compiled from
# build.sh's patched copy of the PR's files (third-party/zephyr-pr-116784; patches: ../../../patches). Mirrors the PR's own CMakeLists.txt, with two changes:
# power.c is always compiled (the PR compiles it only with CONFIG_PM), because it holds
# PowerCC26X2_config and the Power_init() hook that the UART and GPIO drivers need; and
# ccfg.c and its linker section are built only with CONFIG_CC13X4_CC26X4_CCFG_IN_IMAGE (the
# PR builds ccfg.c always), so an image holds the customer configuration only when asked.

if(NOT DEFINED ENV{TI_PR_116784})
  message(FATAL_ERROR "TI_PR_116784 is not set (use build.sh)")
endif()
set(pr_soc $ENV{TI_PR_116784}/soc/ti/simplelink/cc13x4_cc26x4)

zephyr_sources(${pr_soc}/soc.c)
zephyr_sources_ifdef(CONFIG_CC13X4_CC26X4_CCFG_IN_IMAGE ${pr_soc}/ccfg.c)
zephyr_sources(${pr_soc}/power.c)
zephyr_sources_ifdef(CONFIG_POWEROFF ${pr_soc}/poweroff.c)

# This folder first, so a header here can stand in front of one from the PR.
zephyr_include_directories(. ${pr_soc})

zephyr_linker_sources_ifdef(CONFIG_CC13X4_CC26X4_CCFG_IN_IMAGE SECTIONS ${pr_soc}/ccfg.ld)

set(SOC_LINKER_SCRIPT ${ZEPHYR_BASE}/include/zephyr/arch/arm/cortex_m/scripts/linker.ld CACHE INTERNAL "")
