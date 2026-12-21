/*
 * Counters of the S1G 802.15.4 driver (ieee802154_cc13x4_subg.c), for the shell
 * command subg_stat and for anything else that shows them (a diagnostics command, a display).
 * On the include path with the other driver headers (drivers/CMakeLists.txt).
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 */
#ifndef SUBG_DRIVER_STATS_H_
#define SUBG_DRIVER_STATS_H_

#include <errno.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Plain increments in the driver, read unlocked: a copy may be one event apart between
 * fields. */
struct subg_driver_stats {
	uint32_t start, start_fail, stop, slot, slot_late;
	uint32_t tx, tx_rxoff, tx_timed, tx_fail, cca_busy;
	uint32_t ack_ok, ack_fp, ack_none, kept_on;
	uint32_t phy_frames, rx_ack_other, drop_short, drop_filter, drop_nobuf, delivered;
	uint32_t imm_ack, enh_ack, enh_ack_fail;
	uint32_t enh_gen, enh_sec, enh_late, enh_csl; /* why an enhanced ACK failed; CSL ones */
	uint32_t seal_max_us;                         /* longest subg_process_tx() */
	uint32_t seal_max_len;                        /* frame length at that time */
	uint32_t seal_n, seal_sum_us;                 /* secured frames only */
	uint32_t seal_hist[4];                        /* <500, <1000, <2000, >=2000 us */
	uint8_t last_drop[4]; /* FCF, sequence number and length of the last frame the filter
			       * dropped */
};

#if defined(CONFIG_IEEE802154_CC13X4_SUBG_STATS)
/* Copy the counters. Returns 0, or -EINVAL for a null pointer. */
int subg_driver_get_stats(struct subg_driver_stats *out);
/* Clear the counters (what "subg_stat reset" does). */
void subg_driver_reset_stats(void);
#else
/* The driver keeps no counters without CONFIG_IEEE802154_CC13X4_SUBG_STATS. */
static inline int subg_driver_get_stats(struct subg_driver_stats *out)
{
	(void)out;
	return -ENOTSUP;
}

static inline void subg_driver_reset_stats(void)
{
}
#endif

#ifdef __cplusplus
}
#endif

#endif /* SUBG_DRIVER_STATS_H_ */
