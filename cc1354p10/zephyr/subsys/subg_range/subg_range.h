/*
 * subg_range: range test over Thread. Data gathering only; subg_range_shell.c prints.
 * Another front end, a display for one, can call the same functions.
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 */
#ifndef SUBG_RANGE_H_
#define SUBG_RANGE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One echo reply. */
struct subg_range_reply {
	uint16_t seq;
	uint16_t rtt_ms;
	uint16_t size;      /* payload bytes, without the IPv6 and ICMPv6 headers */
	uint8_t hop_limit;
	bool link_valid;    /* rssi and lqi are set */
	int8_t rssi;        /* dBm, of the received reply (averaged over its fragments) */
	uint8_t lqi;        /* as the radio driver reports it */
};

struct subg_range_summary {
	uint16_t sent;
	uint16_t received;
	uint16_t rtt_min_ms, rtt_avg_ms, rtt_max_ms;
	uint16_t link_samples; /* replies that carried RSSI/LQI */
	int8_t rssi_min, rssi_avg, rssi_max;
	uint8_t lqi_min, lqi_avg, lqi_max;
	uint16_t dropped;      /* replies not handed to the caller (queue full) */
};

typedef void (*subg_range_reply_cb_t)(const struct subg_range_reply *reply, void *user);

/*
 * Send count echo requests of size bytes to addr (text), interval_ms apart. Blocks the
 * caller until the last reply or its timeout; cb (may be NULL) runs in the caller's
 * context for each reply. Returns 0, -EINVAL (address), -EBUSY (a ping is running, this
 * one or "ot ping"), -ENODEV (no OpenThread), -EIO (OpenThread refused), -ETIMEDOUT.
 * Do not call from the OpenThread thread.
 */
int subg_range_ping(const char *addr, uint16_t count, uint16_t size, uint32_t interval_ms,
		    subg_range_reply_cb_t cb, void *user, struct subg_range_summary *summary);

struct subg_range_neighbor {
	uint16_t rloc16;
	int8_t avg_rssi;
	int8_t last_rssi;
	uint8_t link_margin;      /* dB above the receive sensitivity OpenThread assumes */
	uint8_t lq_in;            /* 0..3 */
	uint16_t frame_err_rate;  /* 0xffff = 100 % */
	uint16_t msg_err_rate;    /* 0xffff = 100 % */
	uint32_t age_s;           /* since last heard */
	bool is_child;
	bool rx_on_idle;
};

#define SUBG_RANGE_ALL 0xffffU

/* Neighbour table, all (SUBG_RANGE_ALL) or one RLOC16. Returns the number written. */
int subg_range_neighbors(uint16_t rloc16, struct subg_range_neighbor *out, size_t max);

/*
 * Transmit power through otPlatRadioSetTransmitPower(). Zephyr's OpenThread radio layer
 * keeps the value and hands it to the driver at the next transmit or channel change.
 */
int subg_range_set_txpower(int8_t dbm);
/* requested: what OpenThread's radio layer holds. applied: what the radio is set to now
 * (false and untouched when the radio driver gives no way to read it). */
int subg_range_get_txpower(int8_t *requested, bool *applied_valid, int8_t *applied);

#ifdef __cplusplus
}
#endif

#endif /* SUBG_RANGE_H_ */
