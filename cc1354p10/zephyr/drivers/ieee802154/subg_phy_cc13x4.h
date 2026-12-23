/*
 *  Copyright (c) 2017, Texas Instruments Incorporated
 *  All rights reserved.
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted provided that the following conditions are met:
 *  1. Redistributions of source code must retain the above copyright
 *     notice, this list of conditions and the following disclaimer.
 *  2. Redistributions in binary form must reproduce the above copyright
 *     notice, this list of conditions and the following disclaimer in the
 *     documentation and/or other materials provided with the distribution.
 *  3. Neither the name of the copyright holder nor the
 *     names of its contributors may be used to endorse or promote products
 *     derived from this software without specific prior written permission.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 *  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 *  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 *  ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 *  LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 *  CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 *  SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 *  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 *  CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 *  ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 *  POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Parts of this file come, by way of the OpenThread vendor radio file radio_subg.c, from
 * src/radio.c of TexasInstruments/ot-ti (thread-v1.4-ti-2.1). The notice above is TI's
 * and is kept as the licence requires. Modifications Copyright (c) 2026, rupolom.
 */

/*
 * S1G PHY core for CC13x4: IEEE 802.15.4g SUN FSK, 500 kbps 2-GFSK, through TI's RF
 * driver and PROP commands. Derived from the OpenThread vendor radio file
 * radio_subg.c with the OpenThread parts left out, so the same core can sit under a Zephyr
 * ieee802154 driver and under an OpenThread vendor radio file. It uses only TI's RF
 * driver and DPL, nothing from Zephyr.
 *
 * Raw frames, CCA, a 64-bit radio clock, timed transmit and timed receive windows. Address
 * filter, ACK, security and the CSMA loop belong to the layer above.
 *
 * Not re-entrant: the layer above lets one thread at a time call these functions, for
 * example with a mutex. The notify callback runs outside that rule and must call none of them.
 */
#ifndef SUBG_PHY_CC13X4_H_
#define SUBG_PHY_CC13X4_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Channel page 23 as radio_subg.c uses it: channel n is 903 MHz + n * 1 MHz, n = 0..24. */
#define SUBG_PHY_CHANNEL_MIN         0
#define SUBG_PHY_CHANNEL_MAX         24
#define SUBG_PHY_CHANNEL_BASE_KHZ    903000U
#define SUBG_PHY_CHANNEL_SPACING_KHZ 1000U

/* Timing, as radio_subg.c has it. SHR = 7 preamble bytes + 24-bit sync word = 160 us at
 * 500 kbps. The start-to-air figure is TI's 2.4 GHz value, an estimate not yet measured. */
#define SUBG_PHY_RAT_PER_US          4U
#define SUBG_PHY_SHR_US              160U
#define SUBG_PHY_PHR_US              32U
#define SUBG_PHY_TX_START_TO_AIR_US  80U
#define SUBG_PHY_RX_START_LATENCY_US 100U  /* RX command start to receiver ready; estimate */

/* Largest MAC frame without its FCS (127 - 2), as OpenThread hands it over. */
#define SUBG_PHY_MAX_PAYLOAD 125
#define SUBG_PHY_INVALID_RSSI 127

struct subg_phy_frame {
	uint8_t  payload[SUBG_PHY_MAX_PAYLOAD]; /* MAC frame without FCS */
	uint8_t  len;
	int8_t   rssi;
	uint8_t  fcs_len;   /* 2 or 4, from the PHR of the received frame */
	uint32_t rat;       /* RAT tick (4 MHz) captured at sync found */
};

struct subg_phy_stats {
	/* RF core counters of the RX command (rfc_propRxOutput_t) */
	uint16_t rx_ok, rx_nok, rx_ignored, rx_stopped, rx_buf_full;
	int8_t   last_rssi;
	/* this layer */
	uint16_t sw_parse_err, sw_delivered, tx_ok, tx_fail;
};

/* Called from the RF driver's callback context when a frame is ready or RX ended. Keep it
 * short: give a semaphore and return. */
typedef void (*subg_phy_rx_notify_t)(void);

/* All return 0 or a negative errno-style value (-1 not open; -2 bad argument, not tuned
 * or test carrier on; -5 radio; -16 channel busy, from a send with cca). */
int  subg_phy_open(subg_phy_rx_notify_t notify);
void subg_phy_close(void);
int  subg_phy_set_channel(uint8_t channel);   /* CMD_FS; restarts RX if it was on */
int  subg_phy_set_tx_power(int8_t dbm);       /* sets the table entry at or below dbm */
int8_t subg_phy_get_tx_power(void);           /* the entry that was set */
bool subg_phy_ready(void);                    /* open, tuned and no test carrier on */
int  subg_phy_rx_start(void);                 /* continuous RX */
void subg_phy_rx_stop(void);
bool subg_phy_rx_read(struct subg_phy_frame *frame); /* false when nothing is waiting */
int  subg_phy_tx(const uint8_t *payload, uint8_t len, bool cca); /* blocking */
/* Radio clock: the RF core's RAT as 64-bit microseconds. Timestamps of received frames
 * (struct subg_phy_frame.rat) and timed transmit use this clock. */
uint64_t subg_phy_now_us(void);
uint64_t subg_phy_rat_to_us(uint32_t rat);    /* for a RAT capture near now */
/* Transmit with the command started at start_us on the radio clock; the end of the SFD is
 * on air SUBG_PHY_TX_START_TO_AIR_US + SUBG_PHY_SHR_US later. With cca, carrier sense runs
 * in the window just before and a busy channel returns -16 without sending. Blocking. */
int  subg_phy_tx_at(const uint8_t *payload, uint8_t len, uint64_t start_us, bool cca,
		    int8_t cca_threshold_dbm, bool late_ok);
/* Receive from start_us to end_us on the radio clock, then off (a frame in progress at
 * the end is finished). Replaces whatever receive was running. A start in the past
 * begins at once. The notify callback fires for each frame and when the window ends. */
int  subg_phy_rx_window(uint64_t start_us, uint64_t end_us);
bool subg_phy_rx_running(void);
int8_t subg_phy_rssi(void);                   /* needs RX on */
bool subg_phy_channel_clear(int8_t threshold_dbm); /* also false when not ready */
int  subg_phy_tone(bool on, bool modulated);  /* carrier (CW) or PRBS-15 */
void subg_phy_get_stats(struct subg_phy_stats *stats);
uint16_t subg_phy_last_status(void);          /* status word of the last FS/TX/CS command */

#ifdef __cplusplus
}
#endif

#endif /* SUBG_PHY_CC13X4_H_ */
