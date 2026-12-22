/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 *
 * OpenThread project configuration for a Linux border router (ot-br-posix) whose radio is a
 * CC1354P10 running the S1G ot-rcp of the driver folder.
 *
 * Passed to CMake as OT_PROJECT_CONFIG with an absolute path. openthread-core-config.h
 * includes it before the platform and default configuration files, so these values win.
 * The band is defined in one place, the driver folder's header, which the radio
 * co-processor image is built with too. Host and co-processor must agree on it.
 */
#ifndef OPENTHREAD_CORE_OTBR_SUBG_CONFIG_H_
#define OPENTHREAD_CORE_OTBR_SUBG_CONFIG_H_

#include "../openthread-core-subg-config.h"

/* Posix platform: take the supported/preferred channel masks from the RCP
 * (SPINEL_PROP_PHY_CHAN_SUPPORTED), not from a "product config" file.
 *
 * With the config-file feature on (the posix default), otPlatRadioGet
 * SupportedChannelMask() in src/posix/platform/radio.cpp returns the file's
 * mask whenever the file exists and has a channel-mask key. ot-br-posix compiles
 * in the absolute path of openthread/src/posix/platform/openthread.conf.example,
 * which says supported_channel_mask=FCC,0x7fff800 (channels 11-26), and the
 * built-in default is 0x7fff800 too until a region is set. With it on, otbr-agent
 * accepted channel 26 and refused channel 0. With it off, the host uses the RCP's
 * mask, and the RCP is built from the same band header.
 *
 * Power calibration needs the config file (#error in configuration.cpp), so it
 * goes too. Build ot-br-posix with -DOTBR_POWER_CALIBRATION=OFF to match; its
 * D-Bus SetChannelMaxPowers also hard-codes channels 11-26. */
#undef  OPENTHREAD_POSIX_CONFIG_CONFIGURATION_FILE_ENABLE
#define OPENTHREAD_POSIX_CONFIG_CONFIGURATION_FILE_ENABLE 0
#undef  OPENTHREAD_CONFIG_PLATFORM_POWER_CALIBRATION_ENABLE
#define OPENTHREAD_CONFIG_PLATFORM_POWER_CALIBRATION_ENABLE 0

/* CSL: the shared header turns on the CSL receiver and transmitter. A border router
 * host is never a CSL receiver (only sleepy end devices are), and OpenThread's posix
 * platform does not implement the receiver's radio calls. Receiver off; the transmitter
 * stays on for sleepy children. */
#undef  OPENTHREAD_CONFIG_MAC_CSL_RECEIVER_ENABLE
#define OPENTHREAD_CONFIG_MAC_CSL_RECEIVER_ENABLE 0

#endif /* OPENTHREAD_CORE_OTBR_SUBG_CONFIG_H_ */
