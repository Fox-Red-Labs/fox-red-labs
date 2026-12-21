/*
 * Copyright (c) 2019 Brett Witherspoon
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * References are to the IEEE 802.15.4-2020 standard.
 *
 * Origin: Zephyr v4.5.0, drivers/ieee802154/ieee802154_cc13xx_cc26xx.h (the 2.4 GHz
 * driver for CC13x2/CC26x2), adapted to the CC13x4 (CC1354P10). Changes are marked
 * "CC13x4:" (chip) or "OT:" (needed under OpenThread). See ieee802154_cc13x4_2g4.c.
 */

#ifndef IEEE802154_CC13X4_2G4_H_
#define IEEE802154_CC13X4_2G4_H_

#include <zephyr/kernel.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/ieee802154.h>
#include <zephyr/net/ieee802154_radio.h>

#include <ti/drivers/rf/RF.h>

#include <driverlib/rf_common_cmd.h>
#include <driverlib/rf_data_entry.h>
#include <driverlib/rf_ieee_cmd.h>
#include <driverlib/rf_ieee_mailbox.h>
#include <driverlib/rf_mailbox.h>

/* For O-QPSK the physical and MAC timing symbol rates are the same, see section 12.3.3. */
#define IEEE802154_2450MHZ_OQPSK_SYMBOLS_PER_SECOND                                                \
	IEEE802154_PHY_SYMBOLS_PER_SECOND(IEEE802154_PHY_OQPSK_780_TO_2450MHZ_SYMBOL_PERIOD_NS)

/* PHY PIB attribute phyCcaMode - CCA Mode 3: Carrier sense with energy above threshold, see
 * section 11.3, table 11-2 and section 10.2.8
 */
#define IEEE802154_PHY_CCA_MODE 3

#define IEEE802154_PHY_SHR_DURATION 10 /* in symbols, 8 preamble and 2 SFD, see section 12.1.2 */

#define IEEE802154_PHY_SYMBOLS_PER_OCTET 2 /* see section 12.2.1 */

/* ACK is 2 bytes for PHY header + 2 bytes MAC header + 2 bytes MAC footer */
#define IEEE802154_ACK_FRAME_OCTETS 6

/* IEEE 802.15.4-2006 MAC PIB attributes (7.4.2)
 *
 * The macAckWaitDuration attribute does not include aUnitBackoffPeriod for
 * non-beacon enabled PANs (See IEEE 802.15.4-2006 7.5.6.4.2)
 */
#define IEEE802154_MAC_ACK_WAIT_DURATION                                                           \
	(IEEE802154_PHY_A_TURNAROUND_TIME_DEFAULT + IEEE802154_PHY_SHR_DURATION +                  \
	 IEEE802154_ACK_FRAME_OCTETS * IEEE802154_PHY_SYMBOLS_PER_OCTET)

#define CC13XX_CC26XX_RAT_CYCLES_PER_SECOND 4000000

/* RX: 4 (the original has 2); frames are now read by a thread, not in the callback. */
#define CC13XX_CC26XX_NUM_RX_BUF 4

/* Three additional bytes for length, RSSI and correlation values from CPE. */
#define CC13XX_CC26XX_RX_BUF_SIZE (IEEE802154_MAX_PHY_PACKET_SIZE + 3)

#define CC13XX_CC26XX_CPE0_IRQ (INT_RFC_CPE_0 - 16)
#define CC13XX_CC26XX_CPE1_IRQ (INT_RFC_CPE_1 - 16)

#define CC13XX_CC26XX_RECEIVER_SENSITIVITY -100
#define CC13XX_CC26XX_INVALID_RSSI INT8_MIN

struct ieee802154_cc13xx_cc26xx_data {
	RF_Handle rf_handle;
	RF_Object rf_object;
	/* rf_object ends in a ClockP_Struct. hal_ti's own Zephyr clock object (at 5e2cb42,
	 * 64-bit timeouts) is 80 bytes, 12 more than the 68 TI reserves, and the field below
	 * is what follows it;
	 * hal/subg_clockp_zephyr.c keeps the object within 68 bytes (build assert
	 * there), so no padding is needed here. */
	struct net_if *iface;

	uint8_t mac[8]; /* in big endian */

	struct k_mutex tx_mutex;

	dataQueue_t rx_queue;
	rfc_dataEntryPointer_t rx_entry[CC13XX_CC26XX_NUM_RX_BUF];
	uint8_t rx_data[CC13XX_CC26XX_NUM_RX_BUF]
		    [CC13XX_CC26XX_RX_BUF_SIZE] __aligned(4);

	volatile rfc_CMD_FS_t cmd_fs;
	volatile rfc_CMD_IEEE_CCA_REQ_t cmd_ieee_cca_req;
	volatile rfc_CMD_IEEE_RX_t cmd_ieee_rx;
	volatile rfc_CMD_IEEE_CSMA_t cmd_ieee_csma;
	volatile rfc_CMD_IEEE_TX_t cmd_ieee_tx;
	volatile rfc_CMD_IEEE_RX_ACK_t cmd_ieee_rx_ack;
	volatile rfc_CMD_IEEE_ED_SCAN_t cmd_ieee_ed_scan;
	energy_scan_done_cb_t ed_scan_done_cb;
	/* CC13x4: SysConfig gives CMD_RADIO_SETUP_PA for the CC1354P10 (a P device). */
	volatile rfc_CMD_RADIO_SETUP_PA_t cmd_radio_setup;

	volatile int16_t saved_cmdhandle;
	volatile RF_CmdHandle rx_handle;

	/* The background receive command is posted (false after a flush or a yield). */
	volatile bool rx_on;
	/* OT: hand-over of the ACK to a transmitted frame, see ieee802154_handle_ack(). */
	atomic_t ack_state;
	volatile uint8_t ack_seq;
	/* RF core counters and the RSSI of the last frame (pOutput of CMD_IEEE_RX). */
	rfc_ieeeRxOutput_t rx_output;

	/* RX: the receiver is meant to be on (set_channel/start), as opposed to rx_on,
	 * which says the receive command is posted. Differ when the command ended by
	 * itself.
	 */
	volatile bool rx_want;
	struct k_sem rx_sem;           /* given by the RF callback, taken by the RX thread */
	struct k_work_delayable rx_restart_work;
	uint8_t rx_restart_streak;     /* restarts in a row with no frame in between */
};

/* RX: counters for testing, shell command "r2g4_stat". Plain increments, read unlocked. */
struct r2g4_stats {
	/* receive command */
	uint32_t rx_post, rx_post_fail, rx_end, rx_end_unexpected;
	uint32_t restart_auto, restart_filter, restart_tx, restart_start, restart_gave_up;
	uint32_t fs_run, fs_fail, flush, flush_fail;
	uint16_t rx_end_status, fs_status;
	uint64_t rx_end_events;
	/* receive callback */
	uint32_t cb, cb_entry_done, cb_buf_full, cb_other_handle;
	uint64_t cb_last_events, cb_all_events;
	/* frames taken from the queue by the RX thread */
	uint32_t thread_wake, read, drop_short, drop_crc, drop_ignored, drop_nobuf, drop_write,
		drop_recv, ack_used, ack_other, delivered, unfinished;
	int32_t recv_err;
	uint8_t last_drop[4];          /* len, fcf0, fcf1, seq of the last frame not delivered */
	uint8_t last_ok[4];            /* same for the last frame delivered */
	/* transmit */
	uint32_t tx, tx_direct, tx_ok, tx_run_fail, tx_cca_busy, tx_csma_err, tx_err, tx_noack,
		tx_ack_real, tx_ack_fake;
	uint16_t csma_status, tx_status, ack_status;
	uint64_t tx_run_events;
	/* other */
	uint32_t ed, ed_fail, filter, client_err, client_evt;
	int16_t ed_last;
};

#endif /* IEEE802154_CC13X4_2G4_H_ */
