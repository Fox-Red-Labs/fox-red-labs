/*
 * Shell front end of subg_range.c: printing only.
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 */
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>

#include "subg_range.h"

#define SUBG_RANGE_SHELL_NEIGHBORS 16

/* Rate with 0xffff = 100 %, as tenths of a percent. */
static unsigned int subg_range_permille(uint16_t rate)
{
	return (unsigned int)(((uint32_t)rate * 1000U + 32767U) / 65535U);
}

struct subg_range_ping_ctx {
	const struct shell *sh;
	bool first;
	uint16_t last_seq;
};

static void subg_range_print_reply(const struct subg_range_reply *r, void *user)
{
	struct subg_range_ping_ctx *c = user;

	/* A gap between two replies is a loss. Losses before the first reply and after the
	 * last one show only in the summary. */
	if (!c->first) {
		for (uint16_t s = c->last_seq + 1; s != r->seq && (uint16_t)(r->seq - s) < 1000;
		     s++) {
			shell_print(c->sh, "seq %u: no reply", s);
		}
	}
	c->first = false;
	c->last_seq = r->seq;
	if (r->link_valid) {
		shell_print(c->sh, "seq %u: %u B rtt %u ms hlim %u rssi %d dBm lqi %u", r->seq,
			    r->size, r->rtt_ms, r->hop_limit, r->rssi, r->lqi);
	} else {
		shell_print(c->sh, "seq %u: %u B rtt %u ms hlim %u rssi n/a", r->seq, r->size,
			    r->rtt_ms, r->hop_limit);
	}
}

static int subg_range_cmd_ping(const struct shell *sh, size_t argc, char **argv)
{
	struct subg_range_ping_ctx ctx = { .sh = sh, .first = true };
	struct subg_range_summary s;
	unsigned long count = argc > 2 ? strtoul(argv[2], NULL, 0) : 10;
	unsigned long size = argc > 3 ? strtoul(argv[3], NULL, 0) : 64;
	unsigned long interval = argc > 4 ? strtoul(argv[4], NULL, 0) : 1000;
	unsigned int loss;
	int rc;

	if (count < 1 || count > 1000 || size > 1200 || interval < 10 || interval > 60000) {
		shell_error(sh, "count 1..1000, size 0..1200, interval_ms 10..60000");
		return -EINVAL;
	}
	shell_print(sh, "ping %s: %lu x %lu B every %lu ms", argv[1], count, size, interval);
	rc = subg_range_ping(argv[1], (uint16_t)count, (uint16_t)size, (uint32_t)interval,
			     subg_range_print_reply, &ctx, &s);
	if (rc == -EINVAL) {
		shell_error(sh, "bad IPv6 address");
		return rc;
	}
	if (rc == -EBUSY) {
		shell_error(sh, "a ping is already running");
		return rc;
	}
	if (rc != 0 && rc != -ETIMEDOUT) {
		shell_error(sh, "ping not started (%d); is Thread up?", rc);
		return rc;
	}
	if (rc == -ETIMEDOUT) {
		shell_error(sh, "no end report from OpenThread, ping stopped; figures below "
				"cover the replies seen");
	}
	loss = s.sent ? (unsigned int)(((uint32_t)(s.sent - s.received) * 1000U) / s.sent) : 0;
	shell_print(sh, "sent %u received %u loss %u.%u %%  rtt min/avg/max %u/%u/%u ms", s.sent,
		    s.received, loss / 10, loss % 10, s.rtt_min_ms, s.rtt_avg_ms, s.rtt_max_ms);
	if (s.link_samples > 0) {
		shell_print(sh, "rssi min/avg/max %d/%d/%d dBm  lqi min/avg/max %u/%u/%u  (%u replies)",
			    s.rssi_min, s.rssi_avg, s.rssi_max, s.lqi_min, s.lqi_avg, s.lqi_max,
			    s.link_samples);
	} else {
		shell_print(sh, "rssi: no reply carried link information");
	}
	if (s.dropped > 0) {
		shell_print(sh, "%u replies not printed (queue full); they are in the counts", s.dropped);
	}
	return 0;
}

static int subg_range_cmd_listen(const struct shell *sh, size_t argc, char **argv)
{
	static struct subg_range_neighbor nb[SUBG_RANGE_SHELL_NEIGHBORS];
	uint16_t rloc16 = SUBG_RANGE_ALL;
	unsigned long seconds = 10;
	int n;

	if (argc > 1 && strcmp(argv[1], "all") != 0) {
		rloc16 = (uint16_t)strtoul(argv[1], NULL, 16);
	}
	if (argc > 2) {
		seconds = strtoul(argv[2], NULL, 0);
	}
	if (seconds < 1 || seconds > 3600) {
		shell_error(sh, "seconds 1..3600");
		return -EINVAL;
	}
	shell_print(sh, "   t rloc16 kind  avg last margin lq  fer%%  mer%%  age");
	for (unsigned long t = 0; t < seconds; t++) {
		n = subg_range_neighbors(rloc16, nb, ARRAY_SIZE(nb));
		if (n < 0) {
			shell_error(sh, "no OpenThread (%d)", n);
			return n;
		}
		if (n == 0) {
			shell_print(sh, "%4lu (no neighbour)", t);
		}
		for (int i = 0; i < n; i++) {
			unsigned int fer = subg_range_permille(nb[i].frame_err_rate);
			unsigned int mer = subg_range_permille(nb[i].msg_err_rate);

			shell_print(sh, "%4lu 0x%04x %-5s %4d %4d %6u %2u %3u.%u %3u.%u %4u", t,
				    nb[i].rloc16,
				    nb[i].is_child ? (nb[i].rx_on_idle ? "child" : "sleep") : "rtr",
				    nb[i].avg_rssi, nb[i].last_rssi, nb[i].link_margin, nb[i].lq_in,
				    fer / 10, fer % 10, mer / 10, mer % 10,
				    (unsigned int)nb[i].age_s);
		}
		k_sleep(K_SECONDS(1));
	}
	return 0;
}

static int subg_range_cmd_txpower(const struct shell *sh, size_t argc, char **argv)
{
	int8_t requested = 0, applied = 0;
	bool applied_valid = false;
	int rc;

	if (argc > 1) {
		long dbm = strtol(argv[1], NULL, 0);

		if (dbm < -128 || dbm > 126) {
			shell_error(sh, "dBm out of range");
			return -EINVAL;
		}
		rc = subg_range_set_txpower((int8_t)dbm);
		if (rc != 0) {
			shell_error(sh, "not set (%d)", rc);
			return rc;
		}
	}
	rc = subg_range_get_txpower(&requested, &applied_valid, &applied);
	if (rc != 0) {
		shell_error(sh, "not read (%d)", rc);
		return rc;
	}
	if (applied_valid) {
		shell_print(sh, "txpower: requested %d dBm; radio now at %d dBm (the request is "
				"applied at the next transmit, stepped down to a table entry)",
			    requested, applied);
	} else {
		shell_print(sh, "txpower: requested %d dBm (applied at the next transmit)",
			    requested);
	}
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(subg_range_cmds,
	SHELL_CMD_ARG(ping, NULL,
		      "<ipv6> [count=10] [size=64] [interval_ms=1000]: echo with RTT, RSSI and LQI per reply",
		      subg_range_cmd_ping, 2, 3),
	SHELL_CMD_ARG(listen, NULL,
		      "[rloc16 hex|all] [seconds=10]: neighbour RSSI, margin and error rates once a second",
		      subg_range_cmd_listen, 1, 2),
	SHELL_CMD_ARG(txpower, NULL, "[dBm]: set and show the transmit power",
		      subg_range_cmd_txpower, 1, 1),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(subg_range, &subg_range_cmds, "Thread range test (ping, listen, txpower)", NULL);
