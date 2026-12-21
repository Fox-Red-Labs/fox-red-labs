/*
 * Shell front end of subg_diag.c: printing only.
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 */
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>

#include "subg_diag.h"

/* Rate with 0xffff = 100 %, as tenths of a percent. */
static unsigned int subg_diag_permille(uint16_t rate)
{
	return (unsigned int)(((uint32_t)rate * 1000U + 32767U) / 65535U);
}

static void subg_diag_q(const struct shell *sh, const char *name, const otMessageQueueInfo *q)
{
	if (q->mNumMessages > 0) {
		shell_print(sh, "  queue %-10s %u messages, %u buffers, %u bytes", name,
			    q->mNumMessages, q->mNumBuffers, (unsigned int)q->mTotalBytes);
	}
}

#if defined(CONFIG_SUBG_DIAG_DRIVER_STATS)
/* The driver's counters, from the snapshot. The lines read as subg_stat's own, so one
 * parser serves both; subg_stat's "now:" and "aes blocks:" lines are not counters of the
 * structure and are not here. */
static void subg_diag_driver(const struct shell *sh, const struct subg_driver_stats *d)
{
	shell_print(sh, "driver (subg_stat):");
	shell_print(sh, "calls: start %u (fail %u) stop %u slot %u (late %u)", d->start,
		    d->start_fail, d->stop, d->slot, d->slot_late);
	shell_print(sh, "tx: %u rx_off %u timed %u fail %u cca_busy %u", d->tx, d->tx_rxoff,
		    d->tx_timed, d->tx_fail, d->cca_busy);
	shell_print(sh, "tx ack: ok %u with_fp %u none %u kept_on %u", d->ack_ok, d->ack_fp,
		    d->ack_none, d->kept_on);
	shell_print(sh, "rx: phy %u short %u other_ack %u filter %u nobuf %u delivered %u",
		    d->phy_frames, d->drop_short, d->rx_ack_other, d->drop_filter,
		    d->drop_nobuf, d->delivered);
	shell_print(sh, "rx ack sent: imm %u enh %u enh_fail %u", d->imm_ack, d->enh_ack,
		    d->enh_ack_fail);
	shell_print(sh, "enh ack: csl %u fail_gen %u fail_sec %u fail_late %u; seal max %u us, lead %u us",
		    d->enh_csl, d->enh_gen, d->enh_sec, d->enh_late, d->seal_max_us,
		    (uint32_t)CONFIG_IEEE802154_CC13X4_SUBG_SELF_TIMED_LEAD_US);
	shell_print(sh, "seal: n %u avg %u us, max at len %u; <500 %u <1000 %u <2000 %u >=2000 %u",
		    d->seal_n, d->seal_n ? d->seal_sum_us / d->seal_n : 0, d->seal_max_len,
		    d->seal_hist[0], d->seal_hist[1], d->seal_hist[2], d->seal_hist[3]);
	shell_print(sh, "last filtered: fcf %02x %02x seq %02x len %u", d->last_drop[0],
		    d->last_drop[1], d->last_drop[2], d->last_drop[3]);
}
#endif

static void subg_diag_print(const struct shell *sh, const struct subg_diag_snapshot *s)
{
	shell_print(sh, "uptime %u s", s->uptime_s);
	if (!s->ot_valid) {
		shell_print(sh, "OpenThread: no instance");
	} else {
		const otMacCounters *m = &s->mac;
		const otMleCounters *e = &s->mle;

		shell_print(sh, "role %s  rloc16 0x%04x  partition 0x%08x  leader router id %u  "
				"channel %u  pan 0x%04x  txpower %d dBm",
			    otThreadDeviceRoleToString(s->role), s->rloc16,
			    (unsigned int)s->partition_id, s->leader_router_id, s->channel,
			    s->pan_id, s->tx_power_requested);
		if (s->parent_valid) {
			shell_print(sh, "parent 0x%04x  rssi avg %d last %d dBm  lq in %u out %u  "
					"age %u s",
				    s->parent.mRloc16, s->parent_avg_rssi, s->parent_last_rssi,
				    s->parent.mLinkQualityIn, s->parent.mLinkQualityOut,
				    s->parent.mAge);
		}

		shell_print(sh, "neighbours: %u (%u shown)", s->neighbor_total, s->neighbor_count);
		if (s->neighbor_count > 0) {
			shell_print(sh, "  rloc16 kind   avg last margin lq  fer%%  mer%%  age");
		}
		for (int i = 0; i < s->neighbor_count; i++) {
			const otNeighborInfo *n = &s->neighbors[i];
			unsigned int fer = subg_diag_permille(n->mFrameErrorRate);
			unsigned int mer = subg_diag_permille(n->mMessageErrorRate);
			const char *kind = n->mIsChild ? (n->mRxOnWhenIdle ? "child" : "sleep")
						       : "rtr";

			if (s->parent_valid && n->mRloc16 == s->parent.mRloc16) {
				kind = "parent";
			}
			shell_print(sh, "  0x%04x %-6s %4d %4d %6u %2u %3u.%u %3u.%u %4u",
				    n->mRloc16, kind, n->mAverageRssi, n->mLastRssi,
				    n->mLinkMargin, n->mLinkQualityIn, fer / 10, fer % 10,
				    mer / 10, mer % 10, (unsigned int)n->mAge);
		}

		shell_print(sh, "routers: %u (%u shown)", s->router_total, s->router_count);
		if (s->router_count > 0) {
			shell_print(sh, "  id rloc16 nexthop cost lq_in lq_out age link");
		}
		for (int i = 0; i < s->router_count; i++) {
			const otRouterInfo *r = &s->routers[i];

			shell_print(sh, "  %2u 0x%04x %7u %4u %5u %6u %3u %s%s", r->mRouterId,
				    r->mRloc16, r->mNextHop, r->mPathCost, r->mLinkQualityIn,
				    r->mLinkQualityOut, r->mAge, r->mLinkEstablished ? "yes" : "no",
				    r->mRloc16 == s->rloc16 ? " (this node)" : "");
		}

		shell_print(sh, "mac tx: total %u unicast %u broadcast %u ack_req %u acked %u "
				"no_ack %u",
			    m->mTxTotal, m->mTxUnicast, m->mTxBroadcast, m->mTxAckRequested,
			    m->mTxAcked, subg_diag_tx_ackless(m));
		shell_print(sh, "        retries %u cca_fail %u busy_channel %u abort %u "
				"retry_expired direct %u indirect %u",
			    m->mTxRetry, m->mTxErrCca, m->mTxErrBusyChannel, m->mTxErrAbort,
			    m->mTxDirectMaxRetryExpiry, m->mTxIndirectMaxRetryExpiry);
		shell_print(sh, "mac rx: total %u unicast %u broadcast %u duplicates %u fcs_err %u",
			    m->mRxTotal, m->mRxUnicast, m->mRxBroadcast, m->mRxDuplicated,
			    m->mRxErrFcs);
		shell_print(sh, "        sec_err %u no_frame %u unknown_neighbour %u bad_src %u "
				"filtered addr %u dest %u other %u",
			    m->mRxErrSec, m->mRxErrNoFrame, m->mRxErrUnknownNeighbor,
			    m->mRxErrInvalidSrcAddr, m->mRxAddressFiltered, m->mRxDestAddrFiltered,
			    m->mRxErrOther);
		shell_print(sh, "mle: roles entered disabled %u detached %u child %u router %u "
				"leader %u",
			    e->mDisabledRole, e->mDetachedRole, e->mChildRole, e->mRouterRole,
			    e->mLeaderRole);
		shell_print(sh, "     attach attempts %u partition changes %u better partition %u "
				"better parent %u parent changes %u",
			    e->mAttachAttempts, e->mPartitionIdChanges,
			    e->mBetterPartitionAttachAttempts, e->mBetterParentAttachAttempts,
			    e->mParentChanges);
		shell_print(sh, "     seconds as detached %u child %u router %u leader %u",
			    (unsigned int)(e->mDetachedTime / 1000U),
			    (unsigned int)(e->mChildTime / 1000U),
			    (unsigned int)(e->mRouterTime / 1000U),
			    (unsigned int)(e->mLeaderTime / 1000U));
		shell_print(sh, "ip6: tx ok %u fail %u  rx ok %u fail %u", s->ip.mTxSuccess,
			    s->ip.mTxFailure, s->ip.mRxSuccess, s->ip.mRxFailure);
		shell_print(sh, "buffers: total %u free %u most used %u", s->buffers.mTotalBuffers,
			    s->buffers.mFreeBuffers, s->buffers.mMaxUsedBuffers);
		subg_diag_q(sh, "6lo send", &s->buffers.m6loSendQueue);
		subg_diag_q(sh, "6lo reasm", &s->buffers.m6loReassemblyQueue);
		subg_diag_q(sh, "ip6", &s->buffers.mIp6Queue);
		subg_diag_q(sh, "mpl", &s->buffers.mMplQueue);
		subg_diag_q(sh, "mle", &s->buffers.mMleQueue);
		subg_diag_q(sh, "coap", &s->buffers.mCoapQueue);
	}

	if (s->phy_valid) {
		shell_print(sh, "phy: rx ok %u crc_fail %u ignored %u stopped %u buf_full %u "
				"last rssi %d dBm; parse_err %u delivered %u; tx ok %u fail %u; "
				"power %d dBm (16-bit counts, not cleared by reset)",
			    s->phy.rx_ok, s->phy.rx_nok, s->phy.rx_ignored, s->phy.rx_stopped,
			    s->phy.rx_buf_full, s->phy.last_rssi, s->phy.sw_parse_err,
			    s->phy.sw_delivered, s->phy.tx_ok, s->phy.tx_fail, s->phy.tx_power);
	}
#if CONFIG_SUBG_DIAG_MAX_THREADS > 0
	if (s->thread_count > 0) {
		shell_print(sh, "stacks, most used of size: %u threads (%u shown)",
			    s->thread_total, s->thread_count);
		for (int i = 0; i < s->thread_count; i++) {
			shell_print(sh, "  %-15s %5u of %5u", s->threads[i].name,
				    s->threads[i].stack_used, s->threads[i].stack_size);
		}
	}
#endif
}

static int subg_diag_cmd(const struct shell *sh, size_t argc, char **argv)
{
	const struct subg_diag_snapshot *s;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	s = subg_diag_acquire();
	subg_diag_print(sh, s);
#if defined(CONFIG_SUBG_DIAG_DRIVER_STATS)
	if (s->drv_valid) {
		subg_diag_driver(sh, &s->drv);
	}
#endif
	subg_diag_release();
	return 0;
}

static int subg_diag_cmd_reset(const struct shell *sh, size_t argc, char **argv)
{
	int rc = subg_diag_reset();

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

#if defined(CONFIG_SUBG_DIAG_DRIVER_STATS)
	shell_print(sh, "counters cleared: MAC, MLE, IPv6, buffer high-water mark, driver (%d)",
		    rc);
#else
	shell_print(sh, "counters cleared: MAC, MLE, IPv6, buffer high-water mark (%d)", rc);
#endif
	return rc;
}

#if defined(CONFIG_SUBG_DIAG_PERIODIC)
static int subg_diag_cmd_every(const struct shell *sh, size_t argc, char **argv)
{
	if (argc > 1) {
		unsigned long period = strtoul(argv[1], NULL, 0);

		if (period > 86400) {
			shell_error(sh, "seconds 0..86400 (0 stops)");
			return -EINVAL;
		}
		subg_diag_every((uint32_t)period);
	}
	if (subg_diag_period() == 0) {
		shell_print(sh, "periodic report off");
	} else {
		shell_print(sh, "periodic report every %u s", subg_diag_period());
	}
	return 0;
}
#endif

SHELL_STATIC_SUBCMD_SET_CREATE(subg_diag_cmds,
	SHELL_CMD_ARG(reset, NULL, "clear the counters", subg_diag_cmd_reset, 1, 0),
#if defined(CONFIG_SUBG_DIAG_PERIODIC)
	SHELL_CMD_ARG(every, NULL, "[seconds]: one-line report every so often; 0 stops",
		      subg_diag_cmd_every, 1, 1),
#endif
	SHELL_SUBCMD_SET_END);

SHELL_CMD_ARG_REGISTER(subg_diag, &subg_diag_cmds,
		       "Thread node diagnostics on one screen; 'reset', 'every <s>'", subg_diag_cmd,
		       1, 0);
