/*
 * subg_diag: a Thread node's diagnostics in one snapshot. Gathering is here and in
 * subg_diag.c; printing is the caller's (subg_diag_shell.c, or another front end).
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 */
#ifndef SUBG_DIAG_H_
#define SUBG_DIAG_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <openthread/link.h>
#include <openthread/message.h>
#include <openthread/thread.h>
#include <openthread/thread_ftd.h>

#if defined(CONFIG_SUBG_DIAG_DRIVER_STATS)
#include "subg_driver_stats.h" /* module: drivers/ieee802154 */
#endif

#ifdef __cplusplus
extern "C" {
#endif

struct subg_diag_thread {
	char name[16];
	uint16_t stack_size;
	uint16_t stack_used; /* high-water mark */
};

/* Counters of the sub-GHz PHY core (struct subg_phy_stats), copied so this header does
 * not need the driver's. */
struct subg_diag_phy {
	uint16_t rx_ok, rx_nok, rx_ignored, rx_stopped, rx_buf_full;
	uint16_t sw_parse_err, sw_delivered, tx_ok, tx_fail;
	int8_t last_rssi;
	int8_t tx_power; /* dBm the radio is set to now */
};

struct subg_diag_snapshot {
	uint32_t uptime_s;
	bool ot_valid;            /* false: no OpenThread instance, nothing below is set */

	otDeviceRole role;
	uint16_t rloc16;
	uint32_t partition_id;
	uint8_t leader_router_id;
	uint8_t channel;
	uint16_t pan_id;
	int8_t tx_power_requested; /* what OpenThread's radio layer holds */

	bool parent_valid;         /* role child */
	otRouterInfo parent;
	int8_t parent_avg_rssi, parent_last_rssi;

	uint8_t neighbor_count;    /* entries in neighbors[] */
	uint8_t neighbor_total;    /* in the table, may be more */
	otNeighborInfo neighbors[CONFIG_SUBG_DIAG_MAX_NEIGHBORS];

	uint8_t router_count;
	uint8_t router_total;
	otRouterInfo routers[CONFIG_SUBG_DIAG_MAX_ROUTERS]; /* mPathCost, mNextHop inside */

	otMacCounters mac;
	otMleCounters mle;
	otIpCounters ip;
	otBufferInfo buffers;

	bool phy_valid;
	struct subg_diag_phy phy;

#if defined(CONFIG_SUBG_DIAG_DRIVER_STATS)
	bool drv_valid;
	struct subg_driver_stats drv; /* the sub-GHz driver's own counters */
#endif

	uint8_t thread_count;
	uint8_t thread_total;
#if CONFIG_SUBG_DIAG_MAX_THREADS > 0
	struct subg_diag_thread threads[CONFIG_SUBG_DIAG_MAX_THREADS];
#endif
};

/* Fill a snapshot. Takes OpenThread's lock; do not call from the OpenThread thread.
 * Returns 0, or -ENODEV with ot_valid false (uptime, PHY and stacks are still filled). */
int subg_diag_collect(struct subg_diag_snapshot *snap);

/* The module's own snapshot (about 2 kB, so callers need not have one): collect into it
 * and hold it until subg_diag_release(). */
const struct subg_diag_snapshot *subg_diag_acquire(void);
void subg_diag_release(void);

/* Clear OpenThread's MAC, MLE and IPv6 counters and the buffer high-water mark, and
 * with SUBG_DIAG_DRIVER_STATS the driver's counters (these also without an instance). */
int subg_diag_reset(void);

/* One line for a log or a small display. Returns the length written. */
int subg_diag_format_line(const struct subg_diag_snapshot *snap, char *buf, size_t len);

/* TX frames that asked for an ACK and got none. */
static inline uint32_t subg_diag_tx_ackless(const otMacCounters *mac)
{
	return mac->mTxAckRequested - mac->mTxAcked;
}

#if defined(CONFIG_SUBG_DIAG_PERIODIC)
/* Report one line every period_s seconds; 0 stops. */
void subg_diag_every(uint32_t period_s);
uint32_t subg_diag_period(void);
/* Receives each periodic line. Weak: the default prints it with printk. */
void subg_diag_report_line(const struct subg_diag_snapshot *snap, const char *line);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SUBG_DIAG_H_ */
