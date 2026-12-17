/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 *
 * OpenThread build configuration for a sub-GHz Thread network
 * on the CC1354P10.
 *
 * Include after ot-ti's openthread-core-cc13xx_cc26xx-config.h, for example via
 * OPENTHREAD_PROJECT_CORE_CONFIG_FILE. The border router host (ot-br-posix) and
 * the RCP must be built with the same values, or they reject these channels.
 *
 * Not standard Thread: no Thread certification is possible or intended.
 */
#ifndef OPENTHREAD_CORE_SUBG_CONFIG_H_
#define OPENTHREAD_CORE_SUBG_CONFIG_H_

#include <stdint.h>

/* Turn off the standard bands. Required, not cosmetic: OpenThread's
 * src/core/radio/radio.hpp picks the band with an #if/#elif chain that tests
 * 2.4 GHz first, so leaving it at 1 silently wins over PROPRIETARY. Macro names
 * checked against openthread main, src/core/config/misc.h and platform.h. */
#undef  OPENTHREAD_CONFIG_RADIO_2P4GHZ_OQPSK_SUPPORT
#define OPENTHREAD_CONFIG_RADIO_2P4GHZ_OQPSK_SUPPORT 0
#undef  OPENTHREAD_CONFIG_RADIO_915MHZ_OQPSK_SUPPORT
#define OPENTHREAD_CONFIG_RADIO_915MHZ_OQPSK_SUPPORT 0

/* Platform-defined band: 902-928 MHz, 2-GFSK 500 kbps 802.15.4g MR-FSK
 * (TI setting_tc778_154g), on channel page 23. No interoperation with any
 * other implementation is claimed. */
#undef  OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_SUPPORT
#define OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_SUPPORT 1
#define OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_CHANNEL_PAGE 23
#define OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_CHANNEL_MIN 0
#define OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_CHANNEL_MAX 24

/* Coexistence. Channel numbering stays 0-24 at 903 + n MHz; channels are
 * removed, never renumbered.
 *
 * Supported mask: every channel except those on or next to the US Z-Wave
 * frequencies as this author understands them (check them against the current
 * Z-Wave specification before relying on this mask):
 *   5 (908)        908.40/908.42 MHz classic R1/R2, 0.4 MHz away
 *   13 (916)       916.00 MHz classic R3, on it
 *   8, 9, 10       912 MHz Z-Wave Long Range primary (taken as about 1.2 MHz wide, an assumption)
 *   16, 17, 18     920 MHz Z-Wave Long Range backup
 * This driver's own signal is taken as about +-311 kHz wide (from the PHY
 * settings, not measured).
 * OpenThread refuses channels outside this mask (Mac::SetPanChannel), the
 * border-router host reads it from the RCP over Spinel. radio_subg.c refuses
 * to tune outside it whatever the host asks only when built with
 * SUBG_ENFORCE_CHANNEL_MASK 1 (below; diag mode is exempt, for leakage
 * measurements).
 *
 * SUBGZ_FULL_MASK=1 (build-ot-ti.sh env): all 25 page-23 channels, so a host
 * can tune the radio to any channel. The preferred mask and the power caps
 * below still apply. */
#define SUBG_ZWAVE_GUARD_MASK 0x0072720U /* 5, 8, 9, 10, 13, 16, 17, 18 */
/* Driver-level refusal of channels outside the mask (radio_subg.c channelAllowed), for
 * a host that tunes to channels outside the RCP's supported-channel mask.
 * Off by default.
 * Known limitation: an earlier form hung the RCP when a host worked on a
 * refused channel.
 * An error return where OpenThread's SubMac asserts success was removed as
 * the likely cause; the current form has not been run on hardware. Test images:
 * SUBG_ENFORCE_CHANNEL_MASK=1 in build-ot-ti.sh. The OpenThread core still
 * refuses those channels on FTD/MTD/BR builds (they take the mask from here or from
 * the RCP), and the per-channel TX power caps below apply in every build. */
#ifndef SUBG_ENFORCE_CHANNEL_MASK
#define SUBG_ENFORCE_CHANNEL_MASK 0
#endif

#ifndef SUBGZ_FULL_MASK
#define SUBGZ_FULL_MASK 0
#endif
#if SUBGZ_FULL_MASK
#define OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_CHANNEL_MASK 0x1ffffffU
#else
#define OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_CHANNEL_MASK (0x1ffffffU & ~SUBG_ZWAVE_GUARD_MASK) /* 0x1f8d8df */
#endif

/* Preferred mask (what `dataset init new` and the channel manager pick from):
 * the supported mask minus channels 0-2 and 20-24, left out to stay clear of
 * LoRaWAN US915 uplinks and downlinks as this author understands that plan
 * (check it against the current LoRaWAN regional parameters), and channel 6, which is only 0.6 MHz from
 * Z-Wave 908.4. Leaves 3, 4, 7, 11, 12, 14, 15, 19. Returned by radio_subg.c
 * otPlatRadioGetPreferredChannelMask(). */
#define SUBG_PREFERRED_CHANNEL_MASK 0x008d898U

/* With only the proprietary band, OpenThread has no built-in default channel
 * (mac.cpp, link_raw.cpp). Channel 3 = 906 MHz: its edge is
 * 2.0 MHz from Z-Wave 908.4, the widest gap among the preferred channels, and
 * it is clear of the common LoRaWAN sub-bands. Channel 12 (915 MHz) was not chosen:
 * its edge is only 0.63 MHz from Z-Wave R3 916. (The runs in the README ran
 * on channel 12, set by hand.) */
#define OPENTHREAD_CONFIG_DEFAULT_CHANNEL 3

/* Per-channel TX power caps, dBm (radio_subg.c applies min(requested, cap)).
 * Edge gap to the nearest Z-Wave signal: < 0.5 MHz -> 0 dBm; 0.5-1.5 MHz ->
 * 5 dBm; wider -> no cap (127). First values, to be tuned with leakage
 * measurements. Override the whole table
 * for another region or neighbour profile. */
#ifndef SUBG_CHANNEL_MAX_POWER_DBM
#define SUBG_CHANNEL_MAX_POWER_DBM                                 \
    {                                                              \
        /*  0-4  903-907 */ 127, 127, 127, 127, 5,                 \
        /*  5-9  908-912 */ 0, 0, 5, 0, 0,                         \
        /* 10-14 913-917 */ 0, 5, 5, 0, 5,                         \
        /* 15-19 918-922 */ 5, 0, 0, 0, 5,                         \
        /* 20-24 923-927 */ 127, 127, 127, 127, 127                \
    }
#endif

#if !((SUBG_PREFERRED_CHANNEL_MASK >> OPENTHREAD_CONFIG_DEFAULT_CHANNEL) & 1)
#error "default channel must be in SUBG_PREFERRED_CHANNEL_MASK"
#endif
#if (SUBG_PREFERRED_CHANNEL_MASK & ~OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_CHANNEL_MASK) != 0
#error "SUBG_PREFERRED_CHANNEL_MASK must be a subset of the supported mask"
#endif

/* CSL (receiver and transmitter) and the link-metrics subject: on, as in
 * ot-ti's own config. radio_subg.c has what they need: Enhanced ACK with the
 * CSL IE and the Enh-ACK probing IE, timed TX (mTxDelay) and timed RX
 * windows (otPlatRadioReceiveAt) on the radio timer, otPlatRadioEnableCsl /
 * UpdateCslSampleTime and otPlatRadioConfigureEnhAckProbing. Set explicitly
 * so this file, not ot-ti's, decides. CSL has not been run on hardware. */
#undef  OPENTHREAD_CONFIG_MAC_CSL_RECEIVER_ENABLE
#define OPENTHREAD_CONFIG_MAC_CSL_RECEIVER_ENABLE 1
#undef  OPENTHREAD_CONFIG_MAC_CSL_TRANSMITTER_ENABLE
#define OPENTHREAD_CONFIG_MAC_CSL_TRANSMITTER_ENABLE 1
#undef  OPENTHREAD_CONFIG_MLE_LINK_METRICS_SUBJECT_ENABLE
#define OPENTHREAD_CONFIG_MLE_LINK_METRICS_SUBJECT_ENABLE 1

/* SubMac software fallbacks. radio_subg.c does not claim ACK_TIMEOUT or
 * ENERGY_SCAN. In ot-cli-ftd/mtd SubMac then always does them in software,
 * but in the RCP (and in link-raw mode, ot-cli-radio) it does so only if
 * these are 1. ot-ti leaves ACK timeout at 0 (its 2.4 GHz radio claims
 * ACK_TIMEOUT and ENERGY_SCAN), which would leave this RCP waiting forever for
 * a missing ACK and without energy scan. See SubMac::ShouldHandleAckTimeout
 * and ShouldHandleEnergyScan (openthread src/core/mac/sub_mac.cpp). */
#undef  OPENTHREAD_CONFIG_MAC_SOFTWARE_ACK_TIMEOUT_ENABLE
#define OPENTHREAD_CONFIG_MAC_SOFTWARE_ACK_TIMEOUT_ENABLE 1
#undef  OPENTHREAD_CONFIG_MAC_SOFTWARE_ENERGY_SCAN_ENABLE
#define OPENTHREAD_CONFIG_MAC_SOFTWARE_ENERGY_SCAN_ENABLE 1

/* CSL timing margins for ot-ti's timers. OpenThread's microsecond timer on
 * ot-ti is the FreeRTOS ClockP tick (1 ms). SubMac fires its CSL timer
 * CSL_RECEIVE_TIME_AHEAD before each window to call otPlatRadioReceiveAt;
 * that lead must cover the timer tick, task latency and an RF core power-up
 * (about 1.5 ms incl. the RF driver's margin), or the window starts late.
 * The radio sleeps until the window's absolute start anyway, so a longer lead
 * costs no RX time. Default 320 us. The CSL transmitter asks for the frame
 * MAC_CSL_REQUEST_AHEAD_US before the window; that must cover the timer tick
 * plus AES-CCM* in otPlatRadioTransmit. Default 2000 us. Both are estimates
 * to check on hardware. */
#undef  OPENTHREAD_CONFIG_CSL_RECEIVE_TIME_AHEAD
#define OPENTHREAD_CONFIG_CSL_RECEIVE_TIME_AHEAD 3000
#undef  OPENTHREAD_CONFIG_MAC_CSL_REQUEST_AHEAD_US
#define OPENTHREAD_CONFIG_MAC_CSL_REQUEST_AHEAD_US 3000

/* Channel n center frequency, used by radio_subg.c for CMD_FS. */
#define SUBG_CHANNEL_BASE_KHZ    903000U
#define SUBG_CHANNEL_SPACING_KHZ 1000U
#define SUBG_CHANNEL_TO_KHZ(ch)  (SUBG_CHANNEL_BASE_KHZ + (uint32_t)(ch) * SUBG_CHANNEL_SPACING_KHZ)

#endif /* OPENTHREAD_CORE_SUBG_CONFIG_H_ */
