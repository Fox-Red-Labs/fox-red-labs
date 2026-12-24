/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 *
 * Raw IEEE 802.15.4g frames (500 kbps 2-GFSK, channel n = 903 + n MHz) from a shell,
 * through the S1G PHY core alone (no 802.15.4 driver, no network stack). Made to check
 * the radio against a second board: another one with this image, or one running
 * radio_subg.c under FreeRTOS.
 *
 *   radio open            RF_open (radio setup, CPE patch)
 *   radio ch <0-24>       tune (CMD_FS); prints the command status
 *   radio rx on|off       continuous receive; frames print as they arrive
 *   radio tx <hex>        send one frame (MAC bytes without FCS)
 *   radio txn <n> <len> [gap_ms]   send n frames of len bytes; gap_ms defaults to 10
 *   radio rssi            RSSI now (needs rx on)
 *   radio cca [dBm]       carrier sense, default threshold -80 (needs open and ch, no cw)
 *   radio cw on|mod|off   unmodulated carrier / PRBS-15 / stop
 *   radio power [dBm]     show or set TX power
 *   radio stats [clear]   counters of the RF core and the PHY core (from the last reset of
 *                         the board) and this app's (lines app and test); clear zeroes
 *                         this app's after printing
 *   radio quiet on|off    count received frames without printing each one
 *
 * tx and txn send at once: they do not listen first, and nothing is acknowledged or sent
 * again. A frame from txn holds its number in bytes 0-1 (low byte first, from 0) and i in
 * every later byte i. The receiving side knows such a frame by that pattern and reports how
 * many came, the first and last number, and how often a number did not follow the one
 * before. The bytes are not a MAC header: a peer that parses them as one takes one frame in
 * eight for an ACK.
 */
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include <subg_phy_cc13x4.h>

/* Shortest frame of txn. A real ACK has 3 bytes. */
#define TEST_LEN_MIN 8

/* The PHY core is not re-entrant. Without this lock the receive thread could start the
 * receiver again between "stop receiving" and "send" of the shell's thread, and the send
 * would then wait for a receive command that never ends. */
static K_MUTEX_DEFINE(phy_lock);
static K_SEM_DEFINE(rx_sem, 0, 1);
static bool quiet;

static struct frame_counts {
	uint32_t rx;       /* every frame */
	int32_t rssi_sum;
	uint32_t test;     /* frames of txn */
	uint16_t first, last;
	uint32_t breaks;   /* a number that is not the one before plus 1 */
} counts; /* phy_lock */

static void rx_notify(void)
{
	k_sem_give(&rx_sem);
}

static void count_frame(const struct subg_phy_frame *f)
{
	uint16_t num;

	counts.rx++;
	counts.rssi_sum += f->rssi;
	if (f->len < TEST_LEN_MIN) {
		return;
	}
	for (uint8_t i = 2; i < f->len; i++) {
		if (f->payload[i] != i) {
			return;
		}
	}
	num = f->payload[0] | ((uint16_t)f->payload[1] << 8);
	if (counts.test == 0) {
		counts.first = num;
	} else if (num != (uint16_t)(counts.last + 1)) {
		counts.breaks++;
	}
	counts.last = num;
	counts.test++;
}

static void rx_thread(void *a, void *b, void *c)
{
	static struct subg_phy_frame f;
	bool got;

	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);

	for (;;) {
		k_sem_take(&rx_sem, K_FOREVER);
		do {
			k_mutex_lock(&phy_lock, K_FOREVER);
			got = subg_phy_rx_read(&f);
			if (got) {
				count_frame(&f);
			}
			k_mutex_unlock(&phy_lock);
			if (!got || quiet) {
				continue;
			}
			printk("rx len %u rssi %d fcs %u rat %u:", f.len, f.rssi, f.fcs_len,
			       (unsigned int)f.rat);
			for (uint8_t i = 0; i < f.len; i++) {
				printk(" %02x", f.payload[i]);
			}
			printk("\n");
		} while (got);
	}
}

K_THREAD_DEFINE(rx_tid, 2048, rx_thread, NULL, NULL, NULL, 7, 0, 0);

/* A whole number from lo to hi, or an error on the shell. */
static int arg_int(const struct shell *sh, const char *arg, int lo, int hi, int *out)
{
	int err = 0;
	long val = shell_strtol(arg, 10, &err);

	if (err != 0 || val < lo || val > hi) {
		shell_error(sh, "%s: expected a number from %d to %d", arg, lo, hi);
		return -EINVAL;
	}
	*out = (int)val;
	return 0;
}

static int arg_on_off(const struct shell *sh, const char *arg, bool *out)
{
	if (strcmp(arg, "on") != 0 && strcmp(arg, "off") != 0) {
		shell_error(sh, "%s: expected on or off", arg);
		return -EINVAL;
	}
	*out = (strcmp(arg, "on") == 0);
	return 0;
}

static int cmd_open(const struct shell *sh, size_t argc, char **argv)
{
	int rc;

	k_mutex_lock(&phy_lock, K_FOREVER);
	rc = subg_phy_open(rx_notify);
	k_mutex_unlock(&phy_lock);
	shell_print(sh, "open %d", rc);
	return 0;
}

static int cmd_ch(const struct shell *sh, size_t argc, char **argv)
{
	uint16_t status;
	int ch, rc;

	if (arg_int(sh, argv[1], SUBG_PHY_CHANNEL_MIN, SUBG_PHY_CHANNEL_MAX, &ch) != 0) {
		return -EINVAL;
	}
	k_mutex_lock(&phy_lock, K_FOREVER);
	rc = subg_phy_set_channel((uint8_t)ch);
	status = subg_phy_last_status();
	k_mutex_unlock(&phy_lock);
	shell_print(sh, "ch %d (%u kHz) rc %d status 0x%04x", ch,
		    SUBG_PHY_CHANNEL_BASE_KHZ + ch * SUBG_PHY_CHANNEL_SPACING_KHZ, rc, status);
	return 0;
}

static int cmd_rx(const struct shell *sh, size_t argc, char **argv)
{
	bool on;
	int rc = 0;

	if (arg_on_off(sh, argv[1], &on) != 0) {
		return -EINVAL;
	}
	k_mutex_lock(&phy_lock, K_FOREVER);
	if (on) {
		rc = subg_phy_rx_start();
	} else {
		subg_phy_rx_stop();
	}
	k_mutex_unlock(&phy_lock);
	shell_print(sh, "rx %s %d", argv[1], rc);
	return 0;
}

static int send_frame(const uint8_t *buf, uint8_t len, uint16_t *status)
{
	int rc;

	k_mutex_lock(&phy_lock, K_FOREVER);
	rc = subg_phy_tx(buf, len, false);
	*status = subg_phy_last_status();
	k_mutex_unlock(&phy_lock);
	return rc;
}

static int cmd_tx(const struct shell *sh, size_t argc, char **argv)
{
	static uint8_t buf[SUBG_PHY_MAX_PAYLOAD];
	size_t len = hex2bin(argv[1], strlen(argv[1]), buf, sizeof(buf));
	uint16_t status;
	int rc;

	if (len == 0) {
		shell_error(sh, "bad hex");
		return -EINVAL;
	}
	rc = send_frame(buf, (uint8_t)len, &status);
	shell_print(sh, "tx len %u rc %d status 0x%04x", (unsigned int)len, rc, status);
	return 0;
}

static int cmd_txn(const struct shell *sh, size_t argc, char **argv)
{
	static uint8_t buf[SUBG_PHY_MAX_PAYLOAD];
	uint16_t status = 0;
	int n, len, gap = 10;
	int ok = 0;
	int rc;

	if (arg_int(sh, argv[1], 1, UINT16_MAX, &n) != 0 ||
	    arg_int(sh, argv[2], TEST_LEN_MIN, SUBG_PHY_MAX_PAYLOAD, &len) != 0 ||
	    (argc > 3 && arg_int(sh, argv[3], 0, 60000, &gap) != 0)) {
		return -EINVAL;
	}
	for (int i = 0; i < len; i++) {
		buf[i] = (uint8_t)i;
	}
	for (int i = 0; i < n; i++) {
		buf[0] = (uint8_t)(i & 0xff);
		buf[1] = (uint8_t)(i >> 8);
		rc = send_frame(buf, (uint8_t)len, &status);
		if (rc == 0) {
			ok++;
		} else if (rc == -1 || rc == -2) {
			shell_error(sh, "txn stopped at frame %d: rc %d (radio open? tuned? cw off?)",
				    i, rc);
			return -EIO;
		}
		k_msleep(gap);
	}
	shell_print(sh, "txn sent %d ok %d last status 0x%04x", n, ok, status);
	return 0;
}

static int cmd_rssi(const struct shell *sh, size_t argc, char **argv)
{
	int8_t rssi;

	k_mutex_lock(&phy_lock, K_FOREVER);
	rssi = subg_phy_rssi();
	k_mutex_unlock(&phy_lock);
	shell_print(sh, "rssi %d", rssi);
	return 0;
}

static int cmd_cca(const struct shell *sh, size_t argc, char **argv)
{
	uint16_t status;
	int thr = -80;
	bool ready, clear;

	if (argc > 1 && arg_int(sh, argv[1], INT8_MIN, 0, &thr) != 0) {
		return -EINVAL;
	}
	k_mutex_lock(&phy_lock, K_FOREVER);
	ready = subg_phy_ready();
	clear = subg_phy_channel_clear((int8_t)thr);
	status = subg_phy_last_status();
	k_mutex_unlock(&phy_lock);
	if (!ready) {
		shell_error(sh, "cca: not ready (radio open? tuned? cw off?)");
		return -EIO;
	}
	shell_print(sh, "cca thr %d: %s status 0x%04x", thr, clear ? "clear" : "busy", status);
	return 0;
}

static int cmd_cw(const struct shell *sh, size_t argc, char **argv)
{
	bool mod = (strcmp(argv[1], "mod") == 0);
	bool on = mod;
	int rc;

	if (!mod && arg_on_off(sh, argv[1], &on) != 0) {
		return -EINVAL;
	}
	k_mutex_lock(&phy_lock, K_FOREVER);
	rc = subg_phy_tone(on, mod);
	k_mutex_unlock(&phy_lock);
	shell_print(sh, "cw %s rc %d", argv[1], rc);
	return 0;
}

static int cmd_power(const struct shell *sh, size_t argc, char **argv)
{
	int dbm, rc = 0;

	if (argc > 1 && arg_int(sh, argv[1], -20, 20, &dbm) != 0) {
		return -EINVAL;
	}
	k_mutex_lock(&phy_lock, K_FOREVER);
	if (argc > 1) {
		rc = subg_phy_set_tx_power((int8_t)dbm);
	}
	dbm = subg_phy_get_tx_power();
	k_mutex_unlock(&phy_lock);
	if (argc > 1) {
		shell_print(sh, "set rc %d", rc);
	}
	shell_print(sh, "power %d dBm", dbm);
	return 0;
}

static int cmd_stats(const struct shell *sh, size_t argc, char **argv)
{
	bool clear = (argc > 1);
	struct subg_phy_stats st;
	struct frame_counts c;

	if (clear && strcmp(argv[1], "clear") != 0) {
		shell_error(sh, "%s: expected clear, or nothing", argv[1]);
		return -EINVAL;
	}
	k_mutex_lock(&phy_lock, K_FOREVER);
	subg_phy_get_stats(&st);
	c = counts;
	if (clear) {
		memset(&counts, 0, sizeof(counts));
	}
	k_mutex_unlock(&phy_lock);

	shell_print(sh, "core: ok %u nok %u ignored %u stopped %u buffull %u lastrssi %d",
		    st.rx_ok, st.rx_nok, st.rx_ignored, st.rx_stopped, st.rx_buf_full,
		    st.last_rssi);
	shell_print(sh, "phy: delivered %u parse_err %u tx_ok %u tx_fail %u", st.sw_delivered,
		    st.sw_parse_err, st.tx_ok, st.tx_fail);
	shell_print(sh, "app: rx %u avg_rssi %d", (unsigned int)c.rx,
		    c.rx ? (int)(c.rssi_sum / (int32_t)c.rx) : 0);
	shell_print(sh, "test: rx %u first %u last %u breaks %u", (unsigned int)c.test, c.first,
		    c.last, (unsigned int)c.breaks);
	return 0;
}

static int cmd_quiet(const struct shell *sh, size_t argc, char **argv)
{
	if (arg_on_off(sh, argv[1], &quiet) != 0) {
		return -EINVAL;
	}
	shell_print(sh, "quiet %s", quiet ? "on" : "off");
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(radio_cmds,
	SHELL_CMD_ARG(open, NULL, "RF_open", cmd_open, 1, 0),
	SHELL_CMD_ARG(ch, NULL, "<0-24>", cmd_ch, 2, 0),
	SHELL_CMD_ARG(rx, NULL, "on|off", cmd_rx, 2, 0),
	SHELL_CMD_ARG(tx, NULL, "<hex>", cmd_tx, 2, 0),
	SHELL_CMD_ARG(txn, NULL, "<n> <len 8-125> [gap_ms]", cmd_txn, 3, 1),
	SHELL_CMD_ARG(rssi, NULL, "RSSI now", cmd_rssi, 1, 0),
	SHELL_CMD_ARG(cca, NULL, "[threshold dBm]", cmd_cca, 1, 1),
	SHELL_CMD_ARG(cw, NULL, "on|mod|off", cmd_cw, 2, 0),
	SHELL_CMD_ARG(power, NULL, "[dBm]", cmd_power, 1, 1),
	SHELL_CMD_ARG(stats, NULL, "[clear]", cmd_stats, 1, 1),
	SHELL_CMD_ARG(quiet, NULL, "on|off", cmd_quiet, 2, 0),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(radio, &radio_cmds, "S1G radio, raw frames", NULL);

int main(void)
{
	printk("radio_ping: type 'radio open', 'radio ch 8', 'radio rx on'\n");
	return 0;
}
