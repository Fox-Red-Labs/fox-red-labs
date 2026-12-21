/*
 * subg_diag: a Thread node's diagnostics gathered into one structure. Chip and app
 * independent (OpenThread's public API, Zephyr's openthread.h and kernel), except the
 * optional copies of the CC13x4 sub-GHz PHY core's and driver's counters.
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 */
#include <errno.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include <openthread.h>
#include <openthread/instance.h>
#include <openthread/platform/radio.h>

#include "subg_diag.h"

#if defined(CONFIG_IEEE802154_CC13X4_SUBG)
#include "subg_phy_cc13x4.h"
#endif

#if CONFIG_SUBG_DIAG_MAX_THREADS > 0 && defined(CONFIG_THREAD_MONITOR) && \
	defined(CONFIG_THREAD_STACK_INFO) && defined(CONFIG_INIT_STACKS)
#define SUBG_DIAG_STACKS 1
static void subg_diag_thread_cb(const struct k_thread *thread, void *user)
{
	struct subg_diag_snapshot *s = user;
	struct subg_diag_thread *t;
	const char *name;
	size_t unused = 0;

	s->thread_total++;
	if (s->thread_count >= CONFIG_SUBG_DIAG_MAX_THREADS) {
		return;
	}
	t = &s->threads[s->thread_count++];
	name = k_thread_name_get((k_tid_t)thread);
	if (name != NULL && name[0] != '\0') {
		strncpy(t->name, name, sizeof(t->name) - 1);
	} else {
		snprintk(t->name, sizeof(t->name), "%p", thread);
	}
	t->stack_size = (uint16_t)MIN(thread->stack_info.size, UINT16_MAX);
	if (k_thread_stack_space_get(thread, &unused) == 0) {
		t->stack_used = (uint16_t)MIN(thread->stack_info.size - unused, UINT16_MAX);
	}
}
#endif

int subg_diag_collect(struct subg_diag_snapshot *s)
{
	struct otInstance *ot = openthread_get_default_instance();

	memset(s, 0, sizeof(*s));
	s->uptime_s = (uint32_t)(k_uptime_get() / MSEC_PER_SEC);

#if defined(CONFIG_IEEE802154_CC13X4_SUBG)
	{
		struct subg_phy_stats p;

		subg_phy_get_stats(&p);
		s->phy_valid = true;
		s->phy.rx_ok = p.rx_ok;
		s->phy.rx_nok = p.rx_nok;
		s->phy.rx_ignored = p.rx_ignored;
		s->phy.rx_stopped = p.rx_stopped;
		s->phy.rx_buf_full = p.rx_buf_full;
		s->phy.sw_parse_err = p.sw_parse_err;
		s->phy.sw_delivered = p.sw_delivered;
		s->phy.tx_ok = p.tx_ok;
		s->phy.tx_fail = p.tx_fail;
		s->phy.last_rssi = p.last_rssi;
		s->phy.tx_power = subg_phy_get_tx_power();
	}
#endif

#if defined(CONFIG_SUBG_DIAG_DRIVER_STATS)
	s->drv_valid = subg_driver_get_stats(&s->drv) == 0;
#endif

#if defined(SUBG_DIAG_STACKS)
	/* Unlocked: the locked form keeps interrupts off while every stack is scanned, and
	 * the radio is timed from interrupts. The caller must not create threads meanwhile. */
	k_thread_foreach_unlocked(subg_diag_thread_cb, s);
#endif

	if (ot == NULL) {
		return -ENODEV;
	}

	openthread_mutex_lock();
	s->ot_valid = true;
	s->role = otThreadGetDeviceRole(ot);
	s->rloc16 = otThreadGetRloc16(ot);
	s->partition_id = otThreadGetPartitionId(ot);
	s->leader_router_id = otThreadGetLeaderRouterId(ot);
	s->channel = otLinkGetChannel(ot);
	s->pan_id = otLinkGetPanId(ot);
	(void)otPlatRadioGetTransmitPower(ot, &s->tx_power_requested);

	if (s->role == OT_DEVICE_ROLE_CHILD &&
	    otThreadGetParentInfo(ot, &s->parent) == OT_ERROR_NONE) {
		s->parent_valid = true;
		(void)otThreadGetParentAverageRssi(ot, &s->parent_avg_rssi);
		(void)otThreadGetParentLastRssi(ot, &s->parent_last_rssi);
	}

	{
		otNeighborInfoIterator it = OT_NEIGHBOR_INFO_ITERATOR_INIT;
		otNeighborInfo n;

		while (otThreadGetNextNeighborInfo(ot, &it, &n) == OT_ERROR_NONE) {
			if (s->neighbor_total < UINT8_MAX) {
				s->neighbor_total++;
			}
			if (s->neighbor_count < CONFIG_SUBG_DIAG_MAX_NEIGHBORS) {
				s->neighbors[s->neighbor_count++] = n;
			}
		}
	}

#if defined(CONFIG_OPENTHREAD_FTD)
	if (s->role != OT_DEVICE_ROLE_DISABLED && s->role != OT_DEVICE_ROLE_DETACHED) {
		uint8_t max_id = otThreadGetMaxRouterId(ot);
		otRouterInfo r;

		for (uint16_t id = 0; id <= max_id; id++) {
			if (otThreadGetRouterInfo(ot, id, &r) != OT_ERROR_NONE || !r.mAllocated) {
				continue;
			}
			s->router_total++;
			if (s->router_count < CONFIG_SUBG_DIAG_MAX_ROUTERS) {
				s->routers[s->router_count++] = r;
			}
		}
	}
#endif

	s->mac = *otLinkGetCounters(ot);
	s->mle = *otThreadGetMleCounters(ot);
	s->ip = *otThreadGetIp6Counters(ot);
	otMessageGetBufferInfo(ot, &s->buffers);
	openthread_mutex_unlock();
	return 0;
}

static K_MUTEX_DEFINE(subg_diag_mtx);
static struct subg_diag_snapshot subg_diag_snap;

const struct subg_diag_snapshot *subg_diag_acquire(void)
{
	k_mutex_lock(&subg_diag_mtx, K_FOREVER);
	(void)subg_diag_collect(&subg_diag_snap);
	return &subg_diag_snap;
}

void subg_diag_release(void)
{
	k_mutex_unlock(&subg_diag_mtx);
}

int subg_diag_reset(void)
{
	struct otInstance *ot = openthread_get_default_instance();

#if defined(CONFIG_SUBG_DIAG_DRIVER_STATS)
	subg_driver_reset_stats();
#endif
	if (ot == NULL) {
		return -ENODEV;
	}
	openthread_mutex_lock();
	otLinkResetCounters(ot);
	otThreadResetMleCounters(ot);
	otThreadResetIp6Counters(ot);
	otMessageResetBufferInfo(ot);
	openthread_mutex_unlock();
	return 0;
}

int subg_diag_format_line(const struct subg_diag_snapshot *s, char *buf, size_t len)
{
	int best = INT8_MIN, worst = INT8_MAX;

	if (!s->ot_valid) {
		return snprintk(buf, len, "subg: %u s no OpenThread", s->uptime_s);
	}
	for (int i = 0; i < s->neighbor_count; i++) {
		best = MAX(best, s->neighbors[i].mAverageRssi);
		worst = MIN(worst, s->neighbors[i].mAverageRssi);
	}
	if (s->neighbor_count == 0) {
		best = worst = 0;
	}
	return snprintk(buf, len,
			"subg: %u s %s %04x nbr %u rssi best %d worst %d tx %u retry %u noack %u "
			"cca %u rx %u dup %u fcs %u buf %u/%u",
			s->uptime_s, otThreadDeviceRoleToString(s->role), s->rloc16,
			s->neighbor_total, best, worst, s->mac.mTxTotal, s->mac.mTxRetry,
			subg_diag_tx_ackless(&s->mac), s->mac.mTxErrCca, s->mac.mRxTotal,
			s->mac.mRxDuplicated, s->mac.mRxErrFcs, s->buffers.mFreeBuffers,
			s->buffers.mTotalBuffers);
}

#if defined(CONFIG_SUBG_DIAG_PERIODIC)
static K_SEM_DEFINE(subg_diag_kick, 0, 1);
static uint32_t subg_diag_period_s;

__weak void subg_diag_report_line(const struct subg_diag_snapshot *snap, const char *line)
{
	ARG_UNUSED(snap);
	printk("%s\n", line);
}

void subg_diag_every(uint32_t period_s)
{
	subg_diag_period_s = period_s;
	k_sem_give(&subg_diag_kick); /* restart the wait with the new period */
}

uint32_t subg_diag_period(void)
{
	return subg_diag_period_s;
}

static void subg_diag_thread_fn(void *p1, void *p2, void *p3)
{
	static char line[160];

	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	for (;;) {
		uint32_t period = subg_diag_period_s;

		if (k_sem_take(&subg_diag_kick, period ? K_SECONDS(period) : K_FOREVER) == 0) {
			continue; /* period changed */
		}
		const struct subg_diag_snapshot *s = subg_diag_acquire();

		subg_diag_format_line(s, line, sizeof(line));
		subg_diag_report_line(s, line);
		subg_diag_release();
	}
}

K_THREAD_DEFINE(subg_diag_tid, CONFIG_SUBG_DIAG_PERIODIC_STACK_SIZE, subg_diag_thread_fn, NULL,
		NULL, NULL, K_LOWEST_APPLICATION_THREAD_PRIO, 0, 0);
#endif /* CONFIG_SUBG_DIAG_PERIODIC */
