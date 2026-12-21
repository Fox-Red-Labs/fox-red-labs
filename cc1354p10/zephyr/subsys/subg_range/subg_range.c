/*
 * subg_range: range test over Thread, both ends in one image. Chip and app independent:
 * OpenThread's public API and Zephyr's openthread.h only, except one optional read of
 * the CC13x4 PHY core's applied transmit power.
 *
 * Ping: otPingSender sends and times; the RSSI and LQI of each reply come from an
 * ICMPv6 handler of our own (otMessageGetThreadLinkInfo), since otPingSenderReply does
 * not carry them. Both run on the OpenThread thread for the same message, one after the
 * other; whichever comes second completes the record, which goes to the caller through
 * a message queue.
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 */
#include <errno.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

#include <openthread.h>
#include <openthread/icmp6.h>
#include <openthread/instance.h>
#include <openthread/ip6.h>
#include <openthread/message.h>
#include <openthread/ping_sender.h>
#include <openthread/platform/radio.h>
#include <openthread/thread.h>

#include "subg_range.h"

#if defined(CONFIG_IEEE802154_CC13X4_SUBG)
#include "subg_phy_cc13x4.h"
#endif

/* otPingSender waits this long for the last reply when mTimeout is 0 (kDefaultTimeout). */
#define SUBG_RANGE_LAST_REPLY_MS 3000
#define SUBG_RANGE_MARGIN_MS     2000

enum { SUBG_RANGE_EV_REPLY, SUBG_RANGE_EV_DONE };

struct subg_range_ev {
	uint8_t type;
	struct subg_range_reply reply;
	uint16_t sent, received, rtt_min, rtt_max;
	uint32_t rtt_total;
};

K_MSGQ_DEFINE(subg_range_q, sizeof(struct subg_range_ev), 8, 4);

static atomic_t subg_range_busy;
static uint16_t subg_range_dropped; /* OpenThread thread writes, caller reads at the end */

/* The reply being put together; OpenThread thread only. */
static struct {
	struct subg_range_reply reply;
	bool any, have_rtt, have_link;
} subg_range_cur;

static otIcmp6Handler subg_range_icmp_handler;
static bool subg_range_icmp_registered;

static void subg_range_part(uint16_t seq)
{
	if (!subg_range_cur.any || subg_range_cur.reply.seq != seq) {
		memset(&subg_range_cur, 0, sizeof(subg_range_cur));
		subg_range_cur.any = true;
		subg_range_cur.reply.seq = seq;
	}
}

static void subg_range_emit(void)
{
	struct subg_range_ev ev = { .type = SUBG_RANGE_EV_REPLY, .reply = subg_range_cur.reply };

	if (!(subg_range_cur.have_rtt && subg_range_cur.have_link)) {
		return;
	}
	if (k_msgq_put(&subg_range_q, &ev, K_NO_WAIT) != 0) {
		subg_range_dropped++;
	}
	subg_range_cur.any = false;
}

/* OpenThread thread. Sees every ICMPv6 message; only echo replies during a run count. */
static void subg_range_icmp_rx(void *context, otMessage *message, const otMessageInfo *info,
			       const otIcmp6Header *header)
{
	otThreadLinkInfo link;

	ARG_UNUSED(context);
	ARG_UNUSED(info);

	if (!atomic_get(&subg_range_busy) || header->mType != OT_ICMP6_TYPE_ECHO_REPLY) {
		return;
	}
	subg_range_part(sys_be16_to_cpu(header->mData.m16[1]));
	if (otMessageGetThreadLinkInfo(message, &link) == OT_ERROR_NONE) {
		subg_range_cur.reply.link_valid = true;
		subg_range_cur.reply.rssi = link.mRss;
		subg_range_cur.reply.lqi = link.mLqi;
	}
	subg_range_cur.have_link = true;
	subg_range_emit();
}

/* OpenThread thread. */
static void subg_range_on_reply(const otPingSenderReply *reply, void *context)
{
	ARG_UNUSED(context);

	subg_range_part(reply->mSequenceNumber);
	subg_range_cur.reply.rtt_ms = reply->mRoundTripTime;
	subg_range_cur.reply.size = reply->mSize;
	subg_range_cur.reply.hop_limit = reply->mHopLimit;
	subg_range_cur.have_rtt = true;
	subg_range_emit();
}

/* OpenThread thread, after the last reply or its timeout. */
static void subg_range_on_stats(const otPingSenderStatistics *st, void *context)
{
	struct subg_range_ev ev = {
		.type = SUBG_RANGE_EV_DONE,
		.sent = st->mSentCount,
		.received = st->mReceivedCount,
		.rtt_min = st->mMinRoundTripTime,
		.rtt_max = st->mMaxRoundTripTime,
		.rtt_total = st->mTotalRoundTripTime,
	};

	ARG_UNUSED(context);
	/* The caller is waiting for this one; a full queue empties within its print time. */
	(void)k_msgq_put(&subg_range_q, &ev, K_MSEC(500));
}

int subg_range_ping(const char *addr, uint16_t count, uint16_t size, uint32_t interval_ms,
		    subg_range_reply_cb_t cb, void *user, struct subg_range_summary *summary)
{
	struct otInstance *ot = openthread_get_default_instance();
	otPingSenderConfig cfg;
	struct subg_range_summary sum;
	struct subg_range_ev ev;
	int32_t rssi_sum = 0;
	uint32_t lqi_sum = 0;
	k_timepoint_t end;
	otError error;
	int rc = 0;

	if (ot == NULL) {
		return -ENODEV;
	}
	memset(&cfg, 0, sizeof(cfg));
	if (addr == NULL || otIp6AddressFromString(addr, &cfg.mDestination) != OT_ERROR_NONE) {
		return -EINVAL;
	}
	if (count == 0 || interval_ms == 0) {
		return -EINVAL;
	}
	if (!atomic_cas(&subg_range_busy, 0, 1)) {
		return -EBUSY;
	}

	memset(&sum, 0, sizeof(sum));
	sum.rssi_min = INT8_MAX;
	sum.rssi_max = INT8_MIN;
	sum.lqi_min = UINT8_MAX;
	k_msgq_purge(&subg_range_q);

	cfg.mReplyCallback = subg_range_on_reply;
	cfg.mStatisticsCallback = subg_range_on_stats;
	cfg.mSize = size;
	cfg.mCount = count;
	cfg.mInterval = interval_ms;
	cfg.mTimeout = SUBG_RANGE_LAST_REPLY_MS;

	openthread_mutex_lock();
	subg_range_dropped = 0;
	subg_range_cur.any = false;
	if (!subg_range_icmp_registered) {
		subg_range_icmp_handler.mReceiveCallback = subg_range_icmp_rx;
		error = otIcmp6RegisterHandler(ot, &subg_range_icmp_handler);
		subg_range_icmp_registered = (error == OT_ERROR_NONE || error == OT_ERROR_ALREADY);
	}
	error = otPingSenderPing(ot, &cfg);
	openthread_mutex_unlock();

	if (error != OT_ERROR_NONE) {
		atomic_set(&subg_range_busy, 0);
		return error == OT_ERROR_BUSY ? -EBUSY : -EIO;
	}

	end = sys_timepoint_calc(K_MSEC((uint64_t)(count - 1) * interval_ms +
					SUBG_RANGE_LAST_REPLY_MS + SUBG_RANGE_MARGIN_MS));
	for (;;) {
		if (k_msgq_get(&subg_range_q, &ev, sys_timepoint_timeout(end)) != 0) {
			openthread_mutex_lock();
			otPingSenderStop(ot);
			openthread_mutex_unlock();
			rc = -ETIMEDOUT;
			break;
		}
		if (ev.type == SUBG_RANGE_EV_DONE) {
			sum.sent = ev.sent;
			sum.received = ev.received;
			sum.rtt_min_ms = ev.received ? ev.rtt_min : 0;
			sum.rtt_max_ms = ev.rtt_max;
			sum.rtt_avg_ms = ev.received ? (uint16_t)(ev.rtt_total / ev.received) : 0;
			break;
		}
		if (ev.reply.link_valid) {
			sum.link_samples++;
			rssi_sum += ev.reply.rssi;
			lqi_sum += ev.reply.lqi;
			sum.rssi_min = MIN(sum.rssi_min, ev.reply.rssi);
			sum.rssi_max = MAX(sum.rssi_max, ev.reply.rssi);
			sum.lqi_min = MIN(sum.lqi_min, ev.reply.lqi);
			sum.lqi_max = MAX(sum.lqi_max, ev.reply.lqi);
		}
		if (cb != NULL) {
			cb(&ev.reply, user);
		}
	}
	if (sum.link_samples > 0) {
		sum.rssi_avg = (int8_t)(rssi_sum / (int32_t)sum.link_samples);
		sum.lqi_avg = (uint8_t)(lqi_sum / sum.link_samples);
	} else {
		sum.rssi_min = sum.rssi_max = 0;
		sum.lqi_min = 0;
	}
	sum.dropped = subg_range_dropped;
	atomic_set(&subg_range_busy, 0);
	if (summary != NULL) {
		*summary = sum;
	}
	return rc;
}

int subg_range_neighbors(uint16_t rloc16, struct subg_range_neighbor *out, size_t max)
{
	struct otInstance *ot = openthread_get_default_instance();
	otNeighborInfoIterator it = OT_NEIGHBOR_INFO_ITERATOR_INIT;
	otNeighborInfo n;
	size_t count = 0;

	if (ot == NULL) {
		return -ENODEV;
	}
	openthread_mutex_lock();
	while (count < max && otThreadGetNextNeighborInfo(ot, &it, &n) == OT_ERROR_NONE) {
		if (rloc16 != SUBG_RANGE_ALL && n.mRloc16 != rloc16) {
			continue;
		}
		out[count].rloc16 = n.mRloc16;
		out[count].avg_rssi = n.mAverageRssi;
		out[count].last_rssi = n.mLastRssi;
		out[count].link_margin = n.mLinkMargin;
		out[count].lq_in = n.mLinkQualityIn;
		out[count].frame_err_rate = n.mFrameErrorRate;
		out[count].msg_err_rate = n.mMessageErrorRate;
		out[count].age_s = n.mAge;
		out[count].is_child = n.mIsChild;
		out[count].rx_on_idle = n.mRxOnWhenIdle;
		count++;
	}
	openthread_mutex_unlock();
	return (int)count;
}

int subg_range_set_txpower(int8_t dbm)
{
	struct otInstance *ot = openthread_get_default_instance();
	otError error;

	if (ot == NULL) {
		return -ENODEV;
	}
	openthread_mutex_lock();
	error = otPlatRadioSetTransmitPower(ot, dbm);
	openthread_mutex_unlock();
	return error == OT_ERROR_NONE ? 0 : -EIO;
}

int subg_range_get_txpower(int8_t *requested, bool *applied_valid, int8_t *applied)
{
	struct otInstance *ot = openthread_get_default_instance();
	otError error;

	if (ot == NULL) {
		return -ENODEV;
	}
	openthread_mutex_lock();
	error = otPlatRadioGetTransmitPower(ot, requested);
	openthread_mutex_unlock();
#if defined(CONFIG_IEEE802154_CC13X4_SUBG)
	*applied_valid = true;
	*applied = subg_phy_get_tx_power();
#else
	*applied_valid = false;
	ARG_UNUSED(applied);
#endif
	return error == OT_ERROR_NONE ? 0 : -EIO;
}
