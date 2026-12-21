/*
 * Copyright (c) 2019 Brett Witherspoon
 * Copyright (c) 2020 Friedt Professional Engineering Services, Inc
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * 2.4 GHz IEEE 802.15.4 (O-QPSK, 250 kbps) driver for the TI CC13x4 (CC1354P10).
 *
 * Origin: Zephyr v4.5.0, drivers/ieee802154/ieee802154_cc13xx_cc26xx.c, the driver for
 * the sibling CC13x2/CC26x2. Licence header above is the original's.
 *
 * Changes against the original are marked in place:
 *   "CC13x4:" what this chip and the LP-EM-CC1354P10-1 need: setup command, overrides,
 *             power table. Values and override comments are copied from the 2.4 GHz
 *             ti_radio_config.c TI's SysConfig tool writes (Radio Config 1.18.0, SmartRF
 *             Studio data 2.30.0, PHY ieee154; not the file in syscfg/). Copyright (c) 2019-2021
 *             Texas Instruments Incorporated. BSD-3-Clause: syscfg/LICENSE-TI-BSD-3-Clause.txt
 *   "OT:"     what the original lacks for Zephyr's OpenThread glue (ACK frame handed
 *             up, error codes, direct transmit, receiver restart after stop)
 * The radio is still driven the original's way: RF core address filter and automatic
 * immediate ACK, CSMA-CA and ACK wait as chained RF core commands. That is IEEE
 * 802.15.4-2006 behaviour: Thread 1.1 only (no enhanced ACK, no CSL).
 *
 * Receive path, marked "RX:", changed because with the original's nothing was received
 * here (hal_ti at 5e2cb42). "The original" is Zephyr v4.5.0's ieee802154_cc13xx_cc26xx.c,
 * as read. Frames are read from the queue by a thread instead of in the RF driver's
 * callback; a receive command that ends by itself is noticed and posted again; a filter
 * change restarts receive as a channel change does; counters and the shell command r2g4_stat.
 */

#define DT_DRV_COMPAT ti_cc13x4_ieee802154

#define LOG_LEVEL CONFIG_IEEE802154_DRIVER_LOG_LEVEL
#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(ieee802154_cc13x4_2g4);

#include <zephyr/device.h>
#include <errno.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/net/ieee802154_radio.h>
#include <zephyr/net/ieee802154.h>
#include <zephyr/net/net_pkt.h>
#include <zephyr/random/random.h>
#include <string.h>
#include <zephyr/sys/sys_io.h>

#include <driverlib/rf_ieee_mailbox.h>
#include <driverlib/rfc.h>
#include <inc/hw_ccfg.h>
#include <inc/hw_fcfg1.h>
#include <rf_patches/rf_patch_cpe_multi_protocol.h>

#include <ti/drivers/rf/RF.h>

#include "ieee802154_cc13x4_2g4.h"

#if defined(CONFIG_NET_L2_OPENTHREAD)
#include <zephyr/net/openthread.h>
#endif

/* RX: test counters and switches */
static struct r2g4_stats r2g4_st;
#define ST(field) (r2g4_st.field++)
static bool r2g4_no_filter; /* run receive with the frame filter off (and so no auto ACK) */
static bool r2g4_no_fs;     /* skip CMD_FS before CMD_IEEE_RX, as TI's radio.c does */
static bool r2g4_keep_bad;  /* let CRC-error and filtered frames into the queue, to count them */

/* RX: what ends a command, as seen by its callback */
#define RX_END_EVENTS (RF_EventLastCmdDone | RF_EventCmdAborted | RF_EventCmdStopped | \
		       RF_EventCmdCancelled | RF_EventCmdPreempted)
/* RX: the original subscribes RF_EventRxEntryDone only, yet tests RF_EventRxBufFull */
#define RX_CB_EVENTS (RF_EventRxEntryDone | RF_EventRxBufFull)
/* Appended status byte (bAppendCorrCrc): bit 7 CRC error, bit 6 ignored by the filter */
#define RX_STATUS_CRC_ERR 0x80
#define RX_STATUS_IGNORE  0x40
#define RX_RESTART_STREAK_MAX 5

/*
 * CC13x4: overrides for CMD_RADIO_SETUP_PA, override_ieee_802_15_4.json as SysConfig
 * writes it for the CC1354P10 (pOverrides[] in its ti_radio_config.c). The
 * original's two CC13x2 overrides do not apply to this chip.
 */
static uint32_t overrides[] = {
	/* Rx: Set DCDC settings drive strength and deadtime trim */
	(uint32_t)0x00C188C3,
	/* IEEE 802.15.4: Set pilot tone length to 35 us */
	HW_REG_OVERRIDE(0x5334, 0x0690),
	/* IEEE 802.15.4: Set pilot tone length to 35 us */
	HW_REG_OVERRIDE(0x6024, 0x5B20),
	/* IEEE 802.15.4: Enable fast settling during pilot tone */
	(uint32_t)0x10108413,
	/* IEEE 802.15.4: Compensate for modified pilot tone length */
	(uint32_t)0x037B02A3,
	(uint32_t)0xFFFFFFFF
};

/*
 * CC13x4: 2.4 GHz power table, txPowerTable_2400_pa5[] of the same SysConfig output
 * (RF design LP_EM_CC1354P10_1). The board's high PA is on the S1G path only, so
 * 5 dBm is the top here.
 */
static const RF_TxPowerTable_Entry txPowerTable_2_4[] = {
	{-20, RF_TxPowerTable_DEFAULT_PA_ENTRY(7, 3, 0, 0)},   /* 0x00C7 */
	{-18, RF_TxPowerTable_DEFAULT_PA_ENTRY(9, 3, 0, 0)},   /* 0x00C9 */
	{-15, RF_TxPowerTable_DEFAULT_PA_ENTRY(12, 3, 0, 4)},  /* 0x08CC */
	{-12, RF_TxPowerTable_DEFAULT_PA_ENTRY(10, 2, 0, 4)},  /* 0x088A */
	{-10, RF_TxPowerTable_DEFAULT_PA_ENTRY(18, 3, 0, 0)},  /* 0x00D2 */
	{-9, RF_TxPowerTable_DEFAULT_PA_ENTRY(14, 2, 0, 7)},   /* 0x0E8E */
	{-6, RF_TxPowerTable_DEFAULT_PA_ENTRY(19, 2, 0, 11)},  /* 0x1693 */
	{-5, RF_TxPowerTable_DEFAULT_PA_ENTRY(21, 2, 0, 11)},  /* 0x1695 */
	{-3, RF_TxPowerTable_DEFAULT_PA_ENTRY(38, 3, 0, 14)},  /* 0x1CE6 */
	{0, RF_TxPowerTable_DEFAULT_PA_ENTRY(30, 1, 0, 21)},   /* 0x2A5E */
	{1, RF_TxPowerTable_DEFAULT_PA_ENTRY(35, 1, 0, 25)},   /* 0x3263 */
	{2, RF_TxPowerTable_DEFAULT_PA_ENTRY(22, 0, 0, 35)},   /* 0x4616 */
	{3, RF_TxPowerTable_DEFAULT_PA_ENTRY(29, 0, 0, 46)},   /* 0x5C1D */
	{4, RF_TxPowerTable_DEFAULT_PA_ENTRY(41, 0, 0, 64)},   /* 0x8029 */
	{5, RF_TxPowerTable_DEFAULT_PA_ENTRY(63, 0, 0, 0)},    /* 0x003F */
	RF_TxPowerTable_TERMINATION_ENTRY,
};

/* OT: states of drv_data->ack_state */
#define ACK_STATE_IDLE      0
#define ACK_STATE_WAITING   1 /* a frame with the AR bit is on its way */
#define ACK_STATE_DELIVERED 2 /* its ACK went up through ieee802154_handle_ack() */

#define FRAME_TYPE_MASK 0x07
#define FRAME_TYPE_ACK  0x02
#define ACK_PSDU_LEN    3 /* immediate ACK without FCS */

static void ieee802154_cc13xx_cc26xx_rx_done(
	struct ieee802154_cc13xx_cc26xx_data *drv_data);
static int ieee802154_cc13xx_cc26xx_stop(const struct device *dev);

/* TODO remove when rf driver bugfix is pulled in */
static void update_saved_cmdhandle(RF_CmdHandle ch, RF_CmdHandle *saved)
{
	*saved = MAX(ch, *saved);
}

/* This is really the TX callback, because CSMA and TX are chained */
static void cmd_ieee_csma_callback(RF_Handle h, RF_CmdHandle ch, RF_EventMask e)
{
	ARG_UNUSED(h);

	const struct device *const dev = DEVICE_DT_INST_GET(0);
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;

	update_saved_cmdhandle(ch, (RF_CmdHandle *) &drv_data->saved_cmdhandle);

	LOG_DBG("e: 0x%" PRIx64, e);

	if (e & RF_EventInternalError) {
		LOG_ERR("Internal error");
	}
}

static void cmd_ieee_rx_callback(RF_Handle h, RF_CmdHandle ch, RF_EventMask e)
{
	ARG_UNUSED(h);

	const struct device *const dev = DEVICE_DT_INST_GET(0);
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;

	update_saved_cmdhandle(ch, (RF_CmdHandle *) &drv_data->saved_cmdhandle);

	LOG_DBG("e: 0x%" PRIx64, e);

	ST(cb);
	r2g4_st.cb_last_events = e;
	r2g4_st.cb_all_events |= e;

	if (e & RF_EventRxBufFull) {
		LOG_WRN("RX buffer is full");
		ST(cb_buf_full);
	}

	if (e & RF_EventInternalError) {
		LOG_ERR("Internal error");
	}

	/* RX: this runs in the RF driver's SWI, which hal_ti's Zephyr port runs as an
	 * interrupt. The original builds the net_pkt and calls net_recv_data() from
	 * here; now a thread does (as in
	 * ieee802154_cc13x4_subg.c). A full buffer wakes it too, so that it frees the entries.
	 */
	if (e & (RF_EventRxEntryDone | RF_EventRxBufFull)) {
		if (e & RF_EventRxEntryDone) {
			ST(cb_entry_done);
		}
		k_sem_give(&drv_data->rx_sem);
	}

	/* RX: the receive command ended. Expected after our own flush (rx_on is cleared
	 * first, or a newer command has taken rx_handle). Anything else (an error status,
	 * preemption) used to leave rx_on set with no receiver; post it again from a
	 * work item.
	 */
	if (e & RX_END_EVENTS) {
		ST(rx_end);
		r2g4_st.rx_end_events = e;
		r2g4_st.rx_end_status = drv_data->cmd_ieee_rx.status;
		if (ch != drv_data->rx_handle) {
			ST(cb_other_handle);
		} else if (drv_data->rx_on) {
			ST(rx_end_unexpected);
			drv_data->rx_on = false;
			if (drv_data->rx_want) {
				k_work_reschedule(&drv_data->rx_restart_work, K_MSEC(2));
			}
		}
	}
}

static void client_error_callback(RF_Handle h, RF_CmdHandle ch, RF_EventMask e)
{
	ARG_UNUSED(h);
	ARG_UNUSED(ch);
	LOG_DBG("e: 0x%" PRIx64, e);
	ST(client_err);
}

static void client_event_callback(RF_Handle h, RF_ClientEvent event, void *arg)
{
	ARG_UNUSED(h);
	LOG_DBG("event: %d arg: %p", event, arg);
	ST(client_evt);
}

static enum ieee802154_hw_caps
ieee802154_cc13xx_cc26xx_get_capabilities(const struct device *dev)
{
	return IEEE802154_HW_FCS | IEEE802154_HW_FILTER |
	       IEEE802154_HW_RX_TX_ACK | IEEE802154_HW_TX_RX_ACK | IEEE802154_HW_CSMA |
	       IEEE802154_HW_RETRANSMISSION | IEEE802154_HW_ENERGY_SCAN;
}

static int ieee802154_cc13xx_cc26xx_cca(const struct device *dev)
{
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;
	RF_Stat status;

	status = RF_runImmediateCmd(drv_data->rf_handle,
		(uint32_t *)&drv_data->cmd_ieee_cca_req);
	if (status != RF_StatSuccess) {
		LOG_ERR("Failed to request CCA (0x%x)", status);
		return -EIO;
	}

	switch (drv_data->cmd_ieee_cca_req.ccaInfo.ccaState) {
	case 0:
		return 0;
	case 1:
		return -EBUSY;
	default:
		return -EIO;
	}
}

static inline int ieee802154_cc13xx_cc26xx_channel_to_frequency(
	uint16_t channel, uint16_t *frequency, uint16_t *fractFreq)
{
	__ASSERT_NO_MSG(frequency != NULL);
	__ASSERT_NO_MSG(fractFreq != NULL);

	/* See IEEE 802.15.4-2020, section 10.1.3.3. */
	if (channel >= 11 && channel <= 26) {
		*frequency = 2405 + 5 * (channel - 11);
		*fractFreq = 0;
		return 0;
	} else {
		/* TODO: Support S1G for CC13xx rather than having separate drivers */
		*frequency = 0;
		*fractFreq = 0;
		return channel < 11 ? -ENOTSUP : -EINVAL;
	}
}

static int ieee802154_cc13xx_cc26xx_do_set_channel(const struct device *dev,
						uint16_t channel, bool force)
{
	int ret;
	RF_CmdHandle cmd_handle;
	RF_CmdHandle old_handle;
	bool was_on;
	RF_EventMask reason;
	uint16_t freq, fract;
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;

	/* Only stop radio operations and setup RX operations if really needed */
	if (channel == drv_data->cmd_ieee_rx.channel && !force) {
		return 0;
	}

	ret = ieee802154_cc13xx_cc26xx_channel_to_frequency(channel, &freq, &fract);
	if (ret < 0) {
		return ret;
	}

	/* RX: the original takes the mutex after the flush and leaves through "out",
	 * which releases it, when the flush fails: a release without a take. Take it first.
	 */
	k_mutex_lock(&drv_data->tx_mutex, K_FOREVER);

	old_handle = drv_data->rx_handle;
	was_on = drv_data->rx_on;

	/* Abort FG and BG processes */
	if (ieee802154_cc13xx_cc26xx_stop(dev) < 0) {
		ret = -EIO;
		goto out;
	}

	if (!r2g4_no_fs) {
		/* Set the frequency. CMD_IEEE_RX tunes by its channel field and TI's
		 * radio.c never runs CMD_FS; kept from the original because it ran on the
		 * hardware (transmit on the right channel) and because waiting for it also
		 * waits out the abort of the old receive command, whose structure is
		 * posted again below.
		 */
		drv_data->cmd_fs.status = IDLE;
		drv_data->cmd_fs.frequency = freq;
		drv_data->cmd_fs.fractFreq = fract;
		ST(fs_run);
		reason = RF_runCmd(drv_data->rf_handle, (RF_Op *)&drv_data->cmd_fs,
				   RF_PriorityNormal, NULL, 0);
		r2g4_st.fs_status = drv_data->cmd_fs.status;
		if (reason != RF_EventLastCmdDone) {
			LOG_ERR("Failed to set frequency: 0x%" PRIx64, reason);
			ST(fs_fail);
			ret = -EIO;
			goto out;
		}
	} else if (was_on) {
		/* Test switch "nofs": wait for the old receive command to end. */
		(void)RF_pendCmd(drv_data->rf_handle, old_handle, 0);
	}

	/* Run BG receive process on requested channel */
	drv_data->cmd_ieee_rx.status = IDLE;
	drv_data->cmd_ieee_rx.channel = channel;
	drv_data->cmd_ieee_rx.frameFiltOpt.frameFiltEn = r2g4_no_filter ? 0 : 1;
	drv_data->cmd_ieee_rx.frameFiltOpt.autoAckEn = r2g4_no_filter ? 0 : 1;
	drv_data->cmd_ieee_rx.rxConfig.bAutoFlushCrc = r2g4_keep_bad ? 0 : 1;
	drv_data->cmd_ieee_rx.rxConfig.bAutoFlushIgn = r2g4_keep_bad ? 0 : 1;
	drv_data->rx_want = true;
	ST(rx_post);
	cmd_handle = RF_postCmd(drv_data->rf_handle,
		(RF_Op *)&drv_data->cmd_ieee_rx, RF_PriorityNormal,
		cmd_ieee_rx_callback, RX_CB_EVENTS);
	if (cmd_handle < 0) {
		LOG_ERR("Failed to post RX command (%d)", cmd_handle);
		ST(rx_post_fail);
		ret = -EIO;
		goto out;
	}
	drv_data->rx_handle = cmd_handle;
	drv_data->rx_on = true;

	ret = 0;

out:
	k_mutex_unlock(&drv_data->tx_mutex);
	return ret;
}

static int ieee802154_cc13xx_cc26xx_set_channel(const struct device *dev,
						uint16_t channel)
{
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;

	/* OT: after stop() or an energy scan the receive command is gone, and the glue
	 * tunes to the channel it already had. The original returned early there and
	 * stayed deaf.
	 */
	return ieee802154_cc13xx_cc26xx_do_set_channel(dev, channel, !drv_data->rx_on);
}

/* TODO remove when rf driver bugfix is pulled in */
static int ieee802154_cc13xx_cc26xx_reset_channel(
	const struct device *dev)
{
	uint8_t channel;
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;

	/* extract the channel from cmd_ieee_rx */
	channel = drv_data->cmd_ieee_rx.channel;

	__ASSERT_NO_MSG(11 <= channel && channel <= 26);

	LOG_DBG("re-setting channel to %u", channel);

	return ieee802154_cc13xx_cc26xx_do_set_channel(dev, channel, true);
}

static int
ieee802154_cc13xx_cc26xx_filter(const struct device *dev, bool set,
				enum ieee802154_filter_type type,
				const struct ieee802154_filter *filter)
{
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;

	if (!set) {
		return -ENOTSUP;
	}

	ST(filter);

	if (type == IEEE802154_FILTER_TYPE_IEEE_ADDR) {
		memcpy((uint8_t *)&drv_data->cmd_ieee_rx.localExtAddr,
		       filter->ieee_addr,
		       sizeof(drv_data->cmd_ieee_rx.localExtAddr));
	} else if (type == IEEE802154_FILTER_TYPE_SHORT_ADDR) {
		drv_data->cmd_ieee_rx.localShortAddr = filter->short_addr;
	} else if (type == IEEE802154_FILTER_TYPE_PAN_ID) {
		drv_data->cmd_ieee_rx.localPanID = filter->pan_id;
	} else {
		return -ENOTSUP;
	}

	/* OT: with the receiver off, only keep the value; it is used at the next start.
	 *
	 * RX: with it on, restart receive the way a channel change does (flush, wait,
	 * post). The original cancelled the running command and at once posted
	 * the same command structure again, with status and addresses rewritten while
	 * the RF core could still be ending the old one.
	 */
	if (drv_data->rx_on) {
		ST(restart_filter);
		if (ieee802154_cc13xx_cc26xx_do_set_channel(dev, drv_data->cmd_ieee_rx.channel,
							    true) < 0) {
			return -EIO;
		}
	}

	return 0;
}

static int ieee802154_cc13xx_cc26xx_set_txpower(const struct device *dev,
						int16_t dbm)
{
	RF_Stat status;
	const RF_TxPowerTable_Entry *table;
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;

	/* TODO Support S1G for CC13xx */
	table = txPowerTable_2_4;

	/* The table has gaps (no -1, -2, ... dBm) and OpenThread asks for any value:
	 * step down to the nearest entry, and clamp to the table's ends.
	 */
	RF_TxPowerTable_Value power_table_value = table[0].value;

	for (const RF_TxPowerTable_Entry *e = table;
	     e->power != RF_TxPowerTable_INVALID_DBM; e++) {
		if (e->power > dbm) {
			break;
		}
		power_table_value = e->value;
	}

	status = RF_setTxPower(drv_data->rf_handle, power_table_value);
	if (status != RF_StatSuccess) {
		LOG_ERR("RF_setTxPower() failed: %d", status);
		return -EIO;
	}

	return 0;
}

/* OT: hand an immediate ACK up that the RF core matched (CMD_IEEE_RX_ACK ended with
 * ACK or ACKPEND) but that did not come through the receive queue in time.
 */
static void ieee802154_cc13xx_cc26xx_fake_ack(struct ieee802154_cc13xx_cc26xx_data *drv_data,
					      bool pending)
{
#if defined(CONFIG_NET_L2_OPENTHREAD)
	uint8_t psdu[ACK_PSDU_LEN + IEEE802154_FCS_LENGTH] = {
		FRAME_TYPE_ACK | (pending ? 0x10 : 0x00), 0x00, drv_data->ack_seq,
	};
	size_t len = IS_ENABLED(CONFIG_IEEE802154_L2_PKT_INCL_FCS) ? sizeof(psdu) : ACK_PSDU_LEN;
	int8_t rssi = drv_data->rx_output.lastRssi;
	struct net_pkt *pkt;

	pkt = net_pkt_rx_alloc_with_buffer(drv_data->iface, len, NET_AF_UNSPEC, 0, K_NO_WAIT);
	if (!pkt) {
		return;
	}
	if (net_pkt_write(pkt, psdu, len) == 0) {
		net_pkt_cursor_init(pkt);
		net_pkt_set_ieee802154_lqi(pkt, 0);
		net_pkt_set_ieee802154_rssi_dbm(pkt, rssi == CC13XX_CC26XX_INVALID_RSSI
							     ? IEEE802154_MAC_RSSI_DBM_UNDEFINED
							     : rssi);
		(void)ieee802154_handle_ack(drv_data->iface, pkt);
	}
	net_pkt_unref(pkt);
#else
	ARG_UNUSED(drv_data);
	ARG_UNUSED(pending);
#endif
}

/* See IEEE 802.15.4 section 6.2.5.1 and TRM section 25.5.4.3 */
static int ieee802154_cc13xx_cc26xx_tx(const struct device *dev,
				       enum ieee802154_tx_mode mode,
				       struct net_pkt *pkt,
				       struct net_buf *frag)
{
	int r;
	RF_EventMask reason;
	RF_ScheduleCmdParams sched_params = {
		.allowDelay = true,
	};
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;
	bool ack = ieee802154_is_ar_flag_set(frag);
	int retry = CONFIG_IEEE802154_CC13X4_2G4_RADIO_TX_RETRIES;
	/* OT: direct transmit (no CSMA-CA) starts the chain at CMD_IEEE_TX. */
	bool csma = (mode == IEEE802154_TX_MODE_CSMA_CA);
	RF_Op *first_op;
	int fail = -EIO;

	if (mode != IEEE802154_TX_MODE_CSMA_CA && mode != IEEE802154_TX_MODE_DIRECT) {
		LOG_ERR("TX mode %d not supported", mode);
		return -ENOTSUP;
	}

	k_mutex_lock(&drv_data->tx_mutex, K_FOREVER);

	ST(tx);
	if (!csma) {
		ST(tx_direct);
	}

	/* The foreground commands (CSMA, TX, RX_ACK) need the background receive
	 * command; put it back if the radio was stopped (transmit from sleep).
	 */
	if (!drv_data->rx_on) {
		uint8_t channel = drv_data->cmd_ieee_rx.channel;

		ST(restart_tx);

		/* tx_mutex is recursive; the original's handle workaround below takes
		 * the same path with it held.
		 */
		if (channel < 11 || channel > 26 ||
		    ieee802154_cc13xx_cc26xx_do_set_channel(dev, channel, true) < 0) {
			r = -EIO;
			goto out;
		}
	}

	first_op = csma ? (RF_Op *)&drv_data->cmd_ieee_csma : (RF_Op *)&drv_data->cmd_ieee_tx;

	/* Workaround for Issue #29418 where the driver stalls after
	 * wrapping around RF command handle 4096. This change
	 * effectively empties the RF command queue every ~4 minutes
	 * but otherwise causes the system to incur little overhead.
	 * A subsequent SimpleLink SDK release should resolve the issue.
	 */
	if (drv_data->saved_cmdhandle >= BIT(12) - 5) {
		r = ieee802154_cc13xx_cc26xx_reset_channel(dev);
		if (r < 0) {
			goto out;
		}
		drv_data->saved_cmdhandle = -1;
	}

	do {

		drv_data->cmd_ieee_csma.status = IDLE;
		drv_data->cmd_ieee_csma.randomState = sys_rand32_get();

		drv_data->cmd_ieee_tx.status = IDLE;
		drv_data->cmd_ieee_tx.payloadLen = frag->len;
		drv_data->cmd_ieee_tx.pPayload = frag->data;
		drv_data->cmd_ieee_tx.condition.rule =
			ack ? COND_STOP_ON_FALSE : COND_NEVER;

		if (ack) {
			drv_data->cmd_ieee_rx_ack.status = IDLE;
			drv_data->cmd_ieee_rx_ack.seqNo = frag->data[2];
			drv_data->ack_seq = frag->data[2];
			atomic_set(&drv_data->ack_state, ACK_STATE_WAITING);
		}

		reason = RF_runScheduleCmd(drv_data->rf_handle,
			first_op, &sched_params,
			cmd_ieee_csma_callback,
			RF_EventLastFGCmdDone | RF_EventLastCmdDone);
		if ((reason & (RF_EventLastFGCmdDone | RF_EventLastCmdDone))
			== 0) {
			LOG_DBG("Failed to run command (0x%" PRIx64 ")",
				reason);
			ST(tx_run_fail);
			r2g4_st.tx_run_events = reason;
			fail = -EIO;
			continue;
		}

		if (csma && drv_data->cmd_ieee_csma.status != IEEE_DONE_OK) {
			r2g4_st.csma_status = drv_data->cmd_ieee_csma.status;
			if (drv_data->cmd_ieee_csma.status == IEEE_DONE_BUSY) {
				ST(tx_cca_busy);
			} else {
				/* not "channel busy": for example the receiver was not
				 * running (IEEE_DONE_BGEND 0x2406) or a parameter error
				 */
				ST(tx_csma_err);
			}
			/* TODO: According to IEEE 802.15.4 CSMA/CA failure
			 *       fails TX immediately and should not trigger
			 *       attempt (which is reserved for ACK timeouts).
			 */
			LOG_DBG("Channel access failure (0x%x)",
				drv_data->cmd_ieee_csma.status);
			/* OT: the glue maps -EBUSY to "channel access failure". */
			fail = -EBUSY;
			continue;
		}

		if (drv_data->cmd_ieee_tx.status != IEEE_DONE_OK) {
			/* TODO: According to IEEE 802.15.4 transmission failure
			 *       fails TX immediately and should not trigger
			 *       attempt (which is reserved for ACK timeouts).
			 */
			LOG_DBG("Transmit failed (0x%x)",
				drv_data->cmd_ieee_tx.status);
			ST(tx_err);
			r2g4_st.tx_status = drv_data->cmd_ieee_tx.status;
			fail = -EIO;
			continue;
		}

		if (!ack) {
			ST(tx_ok);
			r = 0;
			goto out;
		}

		if (drv_data->cmd_ieee_rx_ack.status == IEEE_DONE_ACK ||
		    drv_data->cmd_ieee_rx_ack.status == IEEE_DONE_ACKPEND) {
			/* OT: the glue wants the ACK frame itself (frame pending bit,
			 * RSSI). Normally the receive callback has passed it up by now;
			 * if it has not, make one from what the RF core reported.
			 */
			/* RX: the queue is read by a thread now; let it run first. */
			if (atomic_get(&drv_data->ack_state) == ACK_STATE_WAITING) {
				k_sleep(K_USEC(500));
			}
			if (atomic_cas(&drv_data->ack_state, ACK_STATE_WAITING,
				       ACK_STATE_IDLE)) {
				ST(tx_ack_fake);
				ieee802154_cc13xx_cc26xx_fake_ack(drv_data,
					drv_data->cmd_ieee_rx_ack.status == IEEE_DONE_ACKPEND);
			} else {
				ST(tx_ack_real);
			}
			ST(tx_ok);
			r = 0;
			goto out;
		}

		LOG_DBG("No acknowledgment (0x%x)",
			drv_data->cmd_ieee_rx_ack.status);
		/* OT: the glue maps -ENOMSG to "no ACK"; -EIO would mean "aborted". */
		ST(tx_noack);
		r2g4_st.ack_status = drv_data->cmd_ieee_rx_ack.status;
		fail = -ENOMSG;
	} while (retry-- > 0);

	LOG_DBG("Failed to TX");
	r = fail;

out:
	atomic_set(&drv_data->ack_state, ACK_STATE_IDLE);
	k_mutex_unlock(&drv_data->tx_mutex);
	return r;
}

/* RX: runs in the RX thread (the original: in the RF callback). Every entry that is not
 * pending is handed back to the RF core whatever happens to its frame; the original
 * left an entry "finished" for good when no net_pkt could be had, and two of those
 * stop all reception.
 */
static void ieee802154_cc13xx_cc26xx_rx_done(
	struct ieee802154_cc13xx_cc26xx_data *drv_data)
{
	struct net_pkt *pkt;
	uint8_t len, seq, status, corr, lqi;
	int8_t rssi;
	uint8_t *sdu;
	int err;

	for (int i = 0; i < CC13XX_CC26XX_NUM_RX_BUF; i++) {
		if (drv_data->rx_entry[i].status == DATA_ENTRY_FINISHED) {
			/* rx_data contains length, psdu, fcs, rssi, corr.
			 * The two trailing len-- post-decrements and optional
			 * len -= 2 underflow uint8_t when len < 4; reject early.
			 */
			ST(read);
			len = drv_data->rx_data[i][0];
			if (len < 4U || len > CC13XX_CC26XX_RX_BUF_SIZE - 1) {
				LOG_WRN("Frame too short");
				ST(drop_short);
				r2g4_st.last_drop[0] = len;
				drv_data->rx_entry[i].status = DATA_ENTRY_PENDING;
				continue;
			}
			sdu = drv_data->rx_data[i] + 1;
			seq = drv_data->rx_data[i][3];
			status = drv_data->rx_data[i][len--];
			corr = status & 0x3F;
			rssi = drv_data->rx_data[i][len--];

			if (!IS_ENABLED(CONFIG_IEEE802154_L2_PKT_INCL_FCS)) {
				len -= 2;
			}

			/* scale 6-bit corr to 8-bit lqi */
			lqi = corr << 2;

			LOG_DBG("Received: len = %u, seq = %u, rssi = %d, lqi = %u",
				len, seq, rssi, lqi);

			/* Only with the test switch "keepbad": frames the RF core would
			 * have flushed itself.
			 */
			if (status & (RX_STATUS_CRC_ERR | RX_STATUS_IGNORE)) {
				if (status & RX_STATUS_CRC_ERR) {
					ST(drop_crc);
				} else {
					ST(drop_ignored);
				}
				goto drop;
			}

			pkt = net_pkt_rx_alloc_with_buffer(
				drv_data->iface, len, NET_AF_UNSPEC, 0, K_NO_WAIT);
			if (!pkt) {
				LOG_WRN("Cannot allocate packet");
				ST(drop_nobuf);
				goto drop;
			}

			if (net_pkt_write(pkt, sdu, len)) {
				LOG_WRN("Cannot write packet");
				net_pkt_unref(pkt);
				ST(drop_write);
				goto drop;
			}

			r2g4_st.last_ok[0] = len;
			r2g4_st.last_ok[1] = sdu[0];
			r2g4_st.last_ok[2] = sdu[1];
			r2g4_st.last_ok[3] = seq;
			drv_data->rx_restart_streak = 0;
			drv_data->rx_entry[i].status = DATA_ENTRY_PENDING;

			net_pkt_set_ieee802154_lqi(pkt, lqi);
			net_pkt_set_ieee802154_rssi_dbm(pkt,
							rssi == CC13XX_CC26XX_INVALID_RSSI
								? IEEE802154_MAC_RSSI_DBM_UNDEFINED
								: rssi);

#if defined(CONFIG_NET_L2_OPENTHREAD)
			/* OT: ACK frames are let through the frame filter (bAcceptFt2Ack)
			 * so that the ACK to our own frame can go up with its pending bit
			 * and RSSI. Only the one being waited for is used; any other ACK
			 * is dropped here.
			 */
			if ((sdu[0] & FRAME_TYPE_MASK) == FRAME_TYPE_ACK) {
				if (seq == drv_data->ack_seq &&
				    atomic_cas(&drv_data->ack_state, ACK_STATE_WAITING,
					       ACK_STATE_DELIVERED)) {
					net_pkt_cursor_init(pkt);
					(void)ieee802154_handle_ack(drv_data->iface, pkt);
					ST(ack_used);
				} else {
					ST(ack_other);
				}
				net_pkt_unref(pkt);
				continue;
			}
#endif

			err = net_recv_data(drv_data->iface, pkt);
			if (err) {
				LOG_WRN("Packet dropped");
				ST(drop_recv);
				r2g4_st.recv_err = err;
				net_pkt_unref(pkt);
			} else {
				ST(delivered);
			}
			continue;
drop:
			r2g4_st.last_drop[0] = len;
			r2g4_st.last_drop[1] = sdu[0];
			r2g4_st.last_drop[2] = sdu[1];
			r2g4_st.last_drop[3] = seq;
			drv_data->rx_entry[i].status = DATA_ENTRY_PENDING;

		} else if (drv_data->rx_entry[i].status ==
			   DATA_ENTRY_UNFINISHED) {
			LOG_WRN("Frame not finished");
			ST(unfinished);
			drv_data->rx_entry[i].status = DATA_ENTRY_PENDING;
		}
	}
}

/* RX: the RX thread. Also wakes once a second, so that a finished entry whose callback
 * never came (the counters show which) is still read.
 */
static void r2g4_rx_thread_fn(void *p1, void *p2, void *p3)
{
	struct ieee802154_cc13xx_cc26xx_data *drv_data = p1;

	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	while (true) {
		if (k_sem_take(&drv_data->rx_sem, K_SECONDS(1)) == 0) {
			ST(thread_wake);
		}
		ieee802154_cc13xx_cc26xx_rx_done(drv_data);
	}
}

/* RX: post the receive command again after it ended by itself. Gives up after a few
 * times in a row without a frame, so that a command the RF core refuses does not
 * spin; set_channel(), start() and tx() still try.
 */
static void r2g4_rx_restart_fn(struct k_work *work)
{
	const struct device *const dev = DEVICE_DT_INST_GET(0);
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;
	uint8_t channel = drv_data->cmd_ieee_rx.channel;

	ARG_UNUSED(work);

	if (drv_data->rx_on || !drv_data->rx_want || channel < 11 || channel > 26) {
		return;
	}
	if (drv_data->rx_restart_streak >= RX_RESTART_STREAK_MAX) {
		ST(restart_gave_up);
		return;
	}
	drv_data->rx_restart_streak++;
	ST(restart_auto);
	(void)ieee802154_cc13xx_cc26xx_do_set_channel(dev, channel, true);
}

static int ieee802154_cc13xx_cc26xx_start(const struct device *dev)
{
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;
	uint8_t channel = drv_data->cmd_ieee_rx.channel;

	/* OT: the original does nothing here, so a stop() followed by a start() on the
	 * same channel left the receiver off. Before the first set_channel() there is
	 * no channel yet and nothing to start.
	 */
	if (!drv_data->rx_on && channel >= 11 && channel <= 26) {
		ST(restart_start);
		return ieee802154_cc13xx_cc26xx_do_set_channel(dev, channel, true);
	}

	return 0;
}

static int ieee802154_cc13xx_cc26xx_stop(const struct device *dev)
{
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;

	RF_Stat status;

	drv_data->rx_on = false;
	ST(flush);
	status = RF_flushCmd(drv_data->rf_handle, RF_CMDHANDLE_FLUSH_ALL, 0);
	if (!(status == RF_StatCmdDoneSuccess
		|| status == RF_StatSuccess
		|| status == RF_StatRadioInactiveError
		|| status == RF_StatInvalidParamsError)) {
		LOG_DBG("Failed to abort radio operations (%d)", status);
		ST(flush_fail);
		return -EIO;
	}

	return 0;
}

/**
 * Stops the interface and yields the radio (tells RF module to power
 * down).
 */
static int ieee802154_cc13xx_cc26xx_stop_if(const struct device *dev)
{
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;
	int ret;

	drv_data->rx_want = false;
	ret = ieee802154_cc13xx_cc26xx_stop(dev);
	if (ret < 0) {
		return ret;
	}

	/* power down radio */
	RF_yield(drv_data->rf_handle);
	return 0;
}

static int
ieee802154_cc13xx_cc26xx_configure(const struct device *dev,
				   enum ieee802154_config_type type,
				   const struct ieee802154_config *config)
{
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;

	switch (type) {
	case IEEE802154_CONFIG_CSMA_CA_BACKOFFS:
		/* OT: the glue sets this before each CSMA-CA transmit. */
		drv_data->cmd_ieee_csma.macMaxCSMABackoffs = config->csma_ca_backoffs;
		return 0;
	default:
		/* Not done: frame pending table (CMD_IEEE_MOD_SRC_MATCH), promiscuous
		 * mode, enhanced ACK, keys, CSL.
		 */
		return -ENOTSUP;
	}
}

/* driver-allocated attribute memory - constant across all driver instances */
IEEE802154_DEFINE_PHY_SUPPORTED_CHANNELS(drv_attr, 11, 26);

static int ieee802154_cc13xx_cc26xx_attr_get(const struct device *dev, enum ieee802154_attr attr,
					     struct ieee802154_attr_value *value)
{
	ARG_UNUSED(dev);

	return ieee802154_attr_get_channel_page_and_range(
		attr, IEEE802154_ATTR_PHY_CHANNEL_PAGE_ZERO_OQPSK_2450_BPSK_868_915,
		&drv_attr.phy_supported_channels, value);
}

static void cmd_ieee_ed_scan_callback(RF_Handle aRfHandle,
				      RF_CmdHandle aRfCmdHandle,
				      RF_EventMask aRfEventMask)
{
	const struct device *const dev = DEVICE_DT_INST_GET(0);
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;
	int maxRssi = IEEE802154_MAC_RSSI_DBM_UNDEFINED;

	if (drv_data->cmd_ieee_ed_scan.status != IEEE_DONE_OK) {
		LOG_DBG("ED Scan failed (%x)", drv_data->cmd_ieee_ed_scan.status);
		ST(ed_fail);
	} else {
		maxRssi = drv_data->cmd_ieee_ed_scan.maxRssi;
		r2g4_st.ed_last = maxRssi;
	}

	drv_data->ed_scan_done_cb(dev, maxRssi);
}

static int ieee802154_cc13xx_cc26xx_ed_scan(const struct device *dev,
				     uint16_t duration,
				     energy_scan_done_cb_t done_cb)
{
	int ret = 0;
	int channel;
	RF_EventMask reason;
	RF_ScheduleCmdParams sched_params = {
		.allowDelay = true,
	};
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;

	channel = drv_data->cmd_ieee_rx.channel;

	drv_data->cmd_ieee_ed_scan.status = IDLE;
	drv_data->cmd_ieee_ed_scan.channel = channel;
	drv_data->cmd_ieee_ed_scan.endTime =
		duration * (CC13XX_CC26XX_RAT_CYCLES_PER_SECOND / 1000);
	drv_data->ed_scan_done_cb = done_cb;
	ST(ed);
	/* The scan takes the receiver's place; the glue asks for receive again after it. */
	drv_data->rx_want = false;

	/* Abort FG and BG processes */
	if (ieee802154_cc13xx_cc26xx_stop(dev) < 0) {
		return -EIO;
	}

	/* Block TX while starting the ED scan */
	k_mutex_lock(&drv_data->tx_mutex, K_FOREVER);

	reason = RF_runScheduleCmd(drv_data->rf_handle,
		(RF_Op *)&drv_data->cmd_ieee_ed_scan, &sched_params,
		cmd_ieee_ed_scan_callback, RF_EventLastCmdDone);
	if ((reason & RF_EventLastCmdDone) == 0) {
		LOG_DBG("Failed to run command (0x%" PRIx64 ")",
			reason);
		ret = -EIO;
	}

	k_mutex_unlock(&drv_data->tx_mutex);
	return ret;
}

static void ieee802154_cc13xx_cc26xx_data_init(const struct device *dev)
{
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;
	uint8_t *mac;

	if (sys_read32(CCFG_BASE + CCFG_O_IEEE_MAC_0) != 0xFFFFFFFF &&
	    sys_read32(CCFG_BASE + CCFG_O_IEEE_MAC_1) != 0xFFFFFFFF) {
		mac = (uint8_t *)(CCFG_BASE + CCFG_O_IEEE_MAC_0);
	} else {
		mac = (uint8_t *)(FCFG1_BASE + FCFG1_O_MAC_15_4_0);
	}

	sys_memcpy_swap(&drv_data->mac, mac, sizeof(drv_data->mac));

	/* Setup circular RX queue (TRM 25.3.2.7) */
	for (int i = 0; i < CC13XX_CC26XX_NUM_RX_BUF; i++) {
		rfc_dataEntryPointer_t *e = &drv_data->rx_entry[i];

		memset(e, 0, sizeof(*e));
		e->pNextEntry = (uint8_t *)&drv_data->rx_entry[(i + 1) % CC13XX_CC26XX_NUM_RX_BUF];
		e->config.type = DATA_ENTRY_TYPE_PTR;
		e->config.lenSz = 1;
		e->length = sizeof(drv_data->rx_data[i]);
		e->pData = drv_data->rx_data[i];
	}

	drv_data->rx_queue.pCurrEntry = (uint8_t *)&drv_data->rx_entry[0];
	drv_data->rx_queue.pLastEntry = NULL;

	k_sem_init(&drv_data->rx_sem, 0, 1);
	k_work_init_delayable(&drv_data->rx_restart_work, r2g4_rx_restart_fn);

	k_mutex_init(&drv_data->tx_mutex);
}

static void ieee802154_cc13xx_cc26xx_iface_init(struct net_if *iface)
{
	const struct device *dev = net_if_get_device(iface);
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;

	net_if_set_link_addr(iface, drv_data->mac, sizeof(drv_data->mac),
			     NET_LINK_IEEE802154);

	drv_data->iface = iface;

	ieee802154_init(iface);
}

static const struct ieee802154_radio_api ieee802154_cc13xx_cc26xx_radio_api = {
	.iface_api.init = ieee802154_cc13xx_cc26xx_iface_init,

	.get_capabilities = ieee802154_cc13xx_cc26xx_get_capabilities,
	.cca = ieee802154_cc13xx_cc26xx_cca,
	.set_channel = ieee802154_cc13xx_cc26xx_set_channel,
	.filter = ieee802154_cc13xx_cc26xx_filter,
	.set_txpower = ieee802154_cc13xx_cc26xx_set_txpower,
	.tx = ieee802154_cc13xx_cc26xx_tx,
	.start = ieee802154_cc13xx_cc26xx_start,
	.stop = ieee802154_cc13xx_cc26xx_stop_if,
	.configure = ieee802154_cc13xx_cc26xx_configure,
	.attr_get = ieee802154_cc13xx_cc26xx_attr_get,
	.ed_scan = ieee802154_cc13xx_cc26xx_ed_scan,
};

static K_KERNEL_STACK_DEFINE(r2g4_rx_stack, CONFIG_IEEE802154_CC13X4_2G4_RX_STACK_SIZE);
static struct k_thread r2g4_rx_thread;

/** RF patches to use (note: RF core keeps a pointer to this, so no stack). */
static RF_Mode rf_mode = {
	/* CC13x4: RF_MODE_AUTO as in SysConfig's RF_prop. All RF_MODE_* names are 0 on
	 * this family (rf_mailbox.h), so this is the same value the original passes.
	 * The CPE patch is the family's multi-protocol patch; cc13x4_cc26x4/rf_patches
	 * has no IEEE-only or BLE-only CPE patch. No MCE or RFE patch for this PHY.
	 */
	.rfMode      = RF_MODE_AUTO,
	.cpePatchFxn = &rf_patch_cpe_multi_protocol,
};

static int ieee802154_cc13xx_cc26xx_init(const struct device *dev)
{
	RF_Params rf_params;
	RF_EventMask reason;
	struct ieee802154_cc13xx_cc26xx_data *drv_data = dev->data;

	/* Initialize driver data */
	ieee802154_cc13xx_cc26xx_data_init(dev);

	/* Setup radio */
	RF_Params_init(&rf_params);
	rf_params.pErrCb = client_error_callback;
	rf_params.pClientEventCb = client_event_callback;

	drv_data->rf_handle = RF_open(&drv_data->rf_object,
		&rf_mode, (RF_RadioSetup *)&drv_data->cmd_radio_setup,
		&rf_params);
	if (drv_data->rf_handle == NULL) {
		LOG_ERR("RF_open() failed");
		return -EIO;
	}

	/*
	 * Run CMD_FS with frequency 0 to ensure RF_currClient is not NULL.
	 * RF_currClient is a static variable in the TI RF Driver library.
	 * If this is not done, then even CMD_ABORT fails.
	 */
	drv_data->cmd_fs.status = IDLE;
	drv_data->cmd_fs.pNextOp = NULL;
	drv_data->cmd_fs.condition.rule = COND_NEVER;
	drv_data->cmd_fs.synthConf.bTxMode = false;
	drv_data->cmd_fs.frequency = 0;
	drv_data->cmd_fs.fractFreq = 0;

	reason = RF_runCmd(drv_data->rf_handle, (RF_Op *)&drv_data->cmd_fs,
		RF_PriorityNormal, NULL, 0);
	r2g4_st.fs_status = drv_data->cmd_fs.status;
	if (reason != RF_EventLastCmdDone) {
		LOG_ERR("Failed to set frequency: 0x%" PRIx64, reason);
		return -EIO;
	}

	k_thread_create(&r2g4_rx_thread, r2g4_rx_stack, K_KERNEL_STACK_SIZEOF(r2g4_rx_stack),
			r2g4_rx_thread_fn, drv_data, NULL, NULL,
			K_PRIO_COOP(CONFIG_IEEE802154_CC13X4_2G4_RX_THREAD_PRIO), 0, K_NO_WAIT);
	k_thread_name_set(&r2g4_rx_thread, "r2g4_rx");

	return 0;
}

static struct ieee802154_cc13xx_cc26xx_data ieee802154_cc13xx_cc26xx_data = {
	.cmd_fs = {
		.commandNo = CMD_FS,
	},

	.cmd_ieee_cca_req = {
		.commandNo = CMD_IEEE_CCA_REQ,
	},

	.cmd_ieee_rx = {
		.commandNo = CMD_IEEE_RX,
		.status = IDLE,
		.pNextOp = NULL,
		.startTrigger.triggerType = TRIG_NOW,
		.condition.rule = COND_NEVER,
		.channel = 0,
		.rxConfig = {
			.bAutoFlushCrc = 1,
			.bAutoFlushIgn = 1,
			.bIncludePhyHdr = 0,
			.bIncludeCrc = 1,
			.bAppendRssi = 1,
			.bAppendCorrCrc = 1,
			.bAppendSrcInd = 0,
			.bAppendTimestamp = 0
		},
		.pRxQ = &ieee802154_cc13xx_cc26xx_data.rx_queue,
		.pOutput = &ieee802154_cc13xx_cc26xx_data.rx_output,
		.frameFiltOpt = {
			.frameFiltEn = 1,
			.frameFiltStop = 0,
			.autoAckEn = 1,
			.slottedAckEn = 0,
			.autoPendEn = 0,
#if defined(CONFIG_NET_L2_OPENTHREAD)
			/* OT: no frame pending table yet, so every automatic ACK says
			 * "frame pending" (the original says "none", and a sleepy child
			 * of this node would never wait for its data).
			 */
			.defaultPend = 1,
#else
			.defaultPend = 0,
#endif
			.bPendDataReqOnly = 0,
			.bPanCoord = 0,
			.maxFrameVersion = 3,
			.fcfReservedMask = 0,
			.modifyFtFilter = 0,
			.bStrictLenFilter = 1
		},
		.frameTypes = {
#if defined(CONFIG_NET_L2_OPENTHREAD)
			.bAcceptFt0Beacon = 1,
#else
			.bAcceptFt0Beacon = 0,
#endif
			.bAcceptFt1Data = 1,
#if defined(CONFIG_NET_L2_OPENTHREAD)
			.bAcceptFt2Ack = 1, /* OT: see rx_done */
#else
			.bAcceptFt2Ack = 0,
#endif
			.bAcceptFt3MacCmd = 1,
			.bAcceptFt4Reserved = 0,
			.bAcceptFt5Reserved = 0,
			.bAcceptFt6Reserved = 0,
			.bAcceptFt7Reserved = 0
		},
		.ccaOpt = {
#if IEEE802154_PHY_CCA_MODE == 1
			.ccaEnEnergy = 1,
			.ccaEnCorr = 0,
#elif IEEE802154_PHY_CCA_MODE == 2
			.ccaEnEnergy = 0,
			.ccaEnCorr = 1,
#elif IEEE802154_PHY_CCA_MODE == 3
			.ccaEnEnergy = 1,
			.ccaEnCorr = 1,
#else
#error "Invalid CCA mode"
#endif
			.ccaEnSync = 1,
			.ccaSyncOp = 0,
			.ccaCorrOp = 0,
			.ccaCorrThr = 3,
		},
		/* See IEEE 802.15.4-2006 6.9.9*/
		.ccaRssiThr = CC13XX_CC26XX_RECEIVER_SENSITIVITY + 10,
		.numExtEntries = 0x00,
		.numShortEntries = 0x00,
		.pExtEntryList = NULL,
		.pShortEntryList = NULL,
		.localExtAddr = 0x0000000000000000,
		.localShortAddr = 0x0000,
		.localPanID = 0x0000,
		.endTrigger.triggerType = TRIG_NEVER
	},

	.cmd_ieee_csma = {
		.commandNo = CMD_IEEE_CSMA,
		.status = IDLE,
		.pNextOp = (rfc_radioOp_t *)&ieee802154_cc13xx_cc26xx_data.cmd_ieee_tx,
		.startTrigger.triggerType = TRIG_NOW,
		.condition.rule = COND_STOP_ON_FALSE,
		.randomState = 0,
		.macMaxBE =
			CONFIG_IEEE802154_CC13X4_2G4_RADIO_CSMA_CA_MAX_BE,
		.macMaxCSMABackoffs =
			CONFIG_IEEE802154_CC13X4_2G4_RADIO_CSMA_CA_MAX_BO,
		.csmaConfig = {
			/* Initial value of CW for unslotted CSMA */
			.initCW = 1,
			/* Unslotted CSMA for non-beacon enabled PAN */
			.bSlotted = 0,
			/* RX stays on during CSMA backoffs */
			.rxOffMode = 0,
		},
		.NB = 0,
		.BE = CONFIG_IEEE802154_CC13X4_2G4_RADIO_CSMA_CA_MIN_BE,
		.remainingPeriods = 0,
		.endTrigger.triggerType = TRIG_NEVER,
	},

	.cmd_ieee_tx = {
		.commandNo = CMD_IEEE_TX,
		.status = IDLE,
		.pNextOp =  (rfc_radioOp_t *)&ieee802154_cc13xx_cc26xx_data.cmd_ieee_rx_ack,
		.startTrigger.triggerType = TRIG_NOW,
		.condition.rule = COND_NEVER,
		.txOpt = {
			/* Automatically insert PHY header */
			.bIncludePhyHdr = 0x0,
			/* Automatically append CRC */
			.bIncludeCrc = 0x0,
			/* Disable long frame testing */
			.payloadLenMsb = 0x0,
		},
		.payloadLen = 0x0,
		.pPayload = NULL,
	},

	.cmd_ieee_rx_ack = {
		.commandNo = CMD_IEEE_RX_ACK,
		.status = IDLE,
		.pNextOp = NULL,
		.startTrigger.triggerType = TRIG_NOW,
		.condition.rule = COND_NEVER,
		.seqNo = 0,
		.endTrigger = {
			.triggerType = TRIG_REL_START,
			.pastTrig = 1,
		},
		.endTime = IEEE802154_MAC_ACK_WAIT_DURATION *
			   CC13XX_CC26XX_RAT_CYCLES_PER_SECOND /
			   IEEE802154_2450MHZ_OQPSK_SYMBOLS_PER_SECOND,
	},

	/* CC13x4: RF_cmdIeeeRadioSetup of the SysConfig output, field for field. */
	.cmd_radio_setup = {
		.commandNo = CMD_RADIO_SETUP_PA,
		.status = IDLE,
		.pNextOp = NULL,
		.startTrigger.triggerType = TRIG_NOW,
		.condition.rule = COND_NEVER,
		.mode = 0x01, /* IEEE 802.15.4 */
		.loDivider = 0x00, /* 2.4 GHz; the antenna switch callback keys on this */
		.config = {
			.frontEndMode = 0x0, /* differential (FRONTEND_24G_DIFF_RF) */
			.biasMode = 0x1,     /* external bias (FRONTEND_24G_EXT_BIAS);
					      * the original has internal (0)
					      */
			.analogCfgMode = 0x0,
			.bNoFsPowerUp = 0x0,
			.bSynthNarrowBand = 0x0,
		},
		.txPower = 0x003F, /* 5 dBm, the SysConfig value; set again per frame */
		.pRegOverride = overrides,
		.pRegOverrideTxStd = NULL,
		.pRegOverrideTx20 = NULL,
	},

	.cmd_ieee_ed_scan = {
		.commandNo = CMD_IEEE_ED_SCAN,
		.status = IDLE,
		.pNextOp = NULL,
		.startTrigger.triggerType = TRIG_NOW,
		.condition.rule = COND_NEVER,
		.endTrigger = {
			.triggerType = TRIG_REL_START,
			.pastTrig = 1,
		},
		.ccaRssiThr = CC13XX_CC26XX_RECEIVER_SENSITIVITY + 10,
		.ccaOpt = {
#if IEEE802154_PHY_CCA_MODE == 1
			.ccaEnEnergy = 1,
			.ccaEnCorr = 0,
#elif IEEE802154_PHY_CCA_MODE == 2
			.ccaEnEnergy = 0,
			.ccaEnCorr = 1,
#elif IEEE802154_PHY_CCA_MODE == 3
			.ccaEnEnergy = 1,
			.ccaEnCorr = 1,
#else
#error "Invalid CCA mode"
#endif
			.ccaEnSync = 1,
			.ccaSyncOp = 0,
			.ccaCorrOp = 1,
			.ccaCorrThr = 3,
		},
	},
};

#if defined(CONFIG_NET_L2_IEEE802154)
#define L2 IEEE802154_L2
#define L2_CTX_TYPE NET_L2_GET_CTX_TYPE(IEEE802154_L2)
#define MTU IEEE802154_MTU
#elif defined(CONFIG_NET_L2_OPENTHREAD)
#define L2 OPENTHREAD_L2
#define L2_CTX_TYPE NET_L2_GET_CTX_TYPE(OPENTHREAD_L2)
#define MTU 1280
#endif

BUILD_ASSERT(IS_ENABLED(CONFIG_SOC_SERIES_CC13X4_CC26X4),
	     "this copy carries CC13x4 radio settings; use the in-tree driver for CC13x2");

#if defined(CONFIG_NET_L2_IEEE802154) || defined(CONFIG_NET_L2_PHY_IEEE802154)
NET_DEVICE_DT_INST_DEFINE(0, ieee802154_cc13xx_cc26xx_init, NULL,
			  &ieee802154_cc13xx_cc26xx_data, NULL,
			  CONFIG_IEEE802154_CC13X4_2G4_INIT_PRIO,
			  &ieee802154_cc13xx_cc26xx_radio_api, L2,
			  L2_CTX_TYPE, MTU);
#else
DEVICE_DT_INST_DEFINE(0, ieee802154_cc13xx_cc26xx_init, NULL,
		      &ieee802154_cc13xx_cc26xx_data, NULL, POST_KERNEL,
		      CONFIG_IEEE802154_CC13X4_2G4_INIT_PRIO,
		      &ieee802154_cc13xx_cc26xx_radio_api);
#endif

#if defined(CONFIG_SHELL)
/* RX: test shell command. */
#include <zephyr/shell/shell.h>

static int r2g4_onoff(const struct shell *sh, size_t argc, char **argv, bool *flag)
{
	if (argc < 3 || (strcmp(argv[2], "on") != 0 && strcmp(argv[2], "off") != 0)) {
		shell_print(sh, "usage: r2g4_stat %s on|off", argv[1]);
		return -EINVAL;
	}
	*flag = (strcmp(argv[2], "on") == 0);
	return 0;
}

static int cmd_r2g4_stat(const struct shell *sh, size_t argc, char **argv)
{
	const struct device *const dev = DEVICE_DT_INST_GET(0);
	struct ieee802154_cc13xx_cc26xx_data *d = dev->data;
	struct r2g4_stats st;
	rfc_ieeeRxOutput_t out;
	uint64_t ext = d->cmd_ieee_rx.localExtAddr;
	uint8_t channel = d->cmd_ieee_rx.channel;
	bool restart = false;

	if (argc > 1 && strcmp(argv[1], "reset") == 0) {
		memset(&r2g4_st, 0, sizeof(r2g4_st));
		memset(&d->rx_output, 0, sizeof(d->rx_output));
		shell_print(sh, "cleared");
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "restart") == 0) {
		restart = true;
	} else if (argc > 1 && strcmp(argv[1], "nofilt") == 0) {
		if (r2g4_onoff(sh, argc, argv, &r2g4_no_filter) != 0) {
			return -EINVAL;
		}
		restart = true;
	} else if (argc > 1 && strcmp(argv[1], "nofs") == 0) {
		if (r2g4_onoff(sh, argc, argv, &r2g4_no_fs) != 0) {
			return -EINVAL;
		}
		restart = true;
	} else if (argc > 1 && strcmp(argv[1], "keepbad") == 0) {
		if (r2g4_onoff(sh, argc, argv, &r2g4_keep_bad) != 0) {
			return -EINVAL;
		}
		restart = true;
	} else if (argc > 1) {
		shell_print(sh, "usage: r2g4_stat [reset | restart | nofilt on|off | nofs on|off | "
				"keepbad on|off]");
		return -EINVAL;
	}
	if (restart) {
		int rc = -ENODEV;

		d->rx_restart_streak = 0;
		if (channel >= 11 && channel <= 26) {
			rc = ieee802154_cc13xx_cc26xx_do_set_channel(dev, channel, true);
		}
		shell_print(sh, "receive restarted on channel %u: rc %d (nofilt %d nofs %d keepbad %d)",
			    channel, rc, r2g4_no_filter, r2g4_no_fs, r2g4_keep_bad);
		return 0;
	}

	st = r2g4_st;
	out = d->rx_output;

	shell_print(sh, "now: rx_on %d want %d ch %u pan %04x short %04x ext %08x%08x filt %d",
		    d->rx_on, d->rx_want, channel, d->cmd_ieee_rx.localPanID,
		    d->cmd_ieee_rx.localShortAddr, (uint32_t)(ext >> 32), (uint32_t)ext,
		    d->cmd_ieee_rx.frameFiltOpt.frameFiltEn);
	shell_print(sh, "rx cmd: status %04x handle %d rssi_now %d; posts %u post_fail %u ended %u "
			"unexpected %u (last end status %04x events %08x%08x)",
		    d->cmd_ieee_rx.status, (int)d->rx_handle, RF_getRssi(d->rf_handle), st.rx_post,
		    st.rx_post_fail, st.rx_end, st.rx_end_unexpected, st.rx_end_status,
		    (uint32_t)(st.rx_end_events >> 32), (uint32_t)st.rx_end_events);
	shell_print(sh, "rx restarts: auto %u gave_up %u filter %u tx %u start %u; flush %u fail %u; "
			"fs %u fail %u last %04x",
		    st.restart_auto, st.restart_gave_up, st.restart_filter, st.restart_tx,
		    st.restart_start, st.flush, st.flush_fail, st.fs_run, st.fs_fail, st.fs_status);
	shell_print(sh, "rx cb: calls %u entry_done %u buf_full %u old_handle %u last %08x%08x "
			"all %08x%08x",
		    st.cb, st.cb_entry_done, st.cb_buf_full, st.cb_other_handle,
		    (uint32_t)(st.cb_last_events >> 32), (uint32_t)st.cb_last_events,
		    (uint32_t)(st.cb_all_events >> 32), (uint32_t)st.cb_all_events);
	shell_print(sh, "rf core: beacon %u data %u ack %u cmd %u other %u nok %u ignored %u "
			"buf_full %u tx_ack %u last_rssi %d max_rssi %d (8-bit, wrap at 256)",
		    out.nRxBeacon, out.nRxData, out.nRxAck, out.nRxMacCmd, out.nRxReserved,
		    out.nRxNok, out.nRxIgnored, out.nRxBufFull, out.nTxAck, out.lastRssi,
		    out.maxRssi);
	shell_print(sh, "queue: %u %u %u %u (0 pending 1 active 2 busy 3 finished 4 unfinished); "
			"thread wakes %u",
		    d->rx_entry[0].status, d->rx_entry[1].status, d->rx_entry[2].status,
		    d->rx_entry[3].status, st.thread_wake);
	shell_print(sh, "rx frames: read %u short %u crc %u ignored %u nobuf %u write %u "
			"recv_fail %u (err %d) ack_used %u ack_other %u unfinished %u delivered %u",
		    st.read, st.drop_short, st.drop_crc, st.drop_ignored, st.drop_nobuf,
		    st.drop_write, st.drop_recv, (int)st.recv_err, st.ack_used, st.ack_other,
		    st.unfinished, st.delivered);
	shell_print(sh, "last delivered: len %u fcf %02x %02x seq %02x; last dropped: len %u "
			"fcf %02x %02x seq %02x",
		    st.last_ok[0], st.last_ok[1], st.last_ok[2], st.last_ok[3], st.last_drop[0],
		    st.last_drop[1], st.last_drop[2], st.last_drop[3]);
	shell_print(sh, "tx: %u direct %u ok %u cca_busy %u csma_err %u (last csma %04x) tx_err %u "
			"(last %04x) no_ack %u (last %04x) run_fail %u (events %08x%08x)",
		    st.tx, st.tx_direct, st.tx_ok, st.tx_cca_busy, st.tx_csma_err, st.csma_status,
		    st.tx_err, st.tx_status, st.tx_noack, st.ack_status, st.tx_run_fail,
		    (uint32_t)(st.tx_run_events >> 32), (uint32_t)st.tx_run_events);
	shell_print(sh, "tx ack: real %u made_up %u; ed: scans %u fail %u last %d; filter calls %u; "
			"client err %u evt %u",
		    st.tx_ack_real, st.tx_ack_fake, st.ed, st.ed_fail, st.ed_last, st.filter,
		    st.client_err, st.client_evt);
	shell_print(sh, "switches: nofilt %d nofs %d keepbad %d", r2g4_no_filter, r2g4_no_fs,
		    r2g4_keep_bad);
	return 0;
}

SHELL_CMD_ARG_REGISTER(r2g4_stat, NULL,
		       "2.4 GHz driver counters; 'reset' clears; 'restart' posts receive again; "
		       "'nofilt|nofs|keepbad on|off' are bench switches",
		       cmd_r2g4_stat, 1, 2);
#endif /* CONFIG_SHELL */
