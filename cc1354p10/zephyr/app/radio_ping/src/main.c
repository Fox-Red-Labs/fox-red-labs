/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 *
 * Raw IEEE 802.15.4g frames (500 kbps 2-GFSK, channel n = 903 + n MHz) from a shell,
 * through the S1G PHY core alone (no 802.15.4 driver, no network stack). Made to check
 * the radio against a second board, for example one running radio_subg.c under FreeRTOS.
 *
 *   radio open            RF_open (radio setup, CPE patch)
 *   radio ch <0-24>       tune (CMD_FS); prints the command status
 *   radio rx on|off       continuous receive; frames print as they arrive
 *   radio tx <hex>        send one frame (MAC bytes without FCS)
 *   radio txn <n> <len> [gap_ms]   send n frames of len bytes, counter in bytes 0-1;
 *                         gap_ms defaults to 10
 *   radio rssi            RSSI now (needs rx on)
 *   radio cca [dBm]       carrier sense, default threshold -80
 *   radio cw on|mod|off   unmodulated carrier / PRBS-15 / stop
 *   radio power [dBm]     show or set TX power
 *   radio stats [clear]   RF core RX counters and this app's counts; clear zeroes the
 *                         app's counts
 *   radio quiet on|off    count received frames without printing each one
 */
#include <stdlib.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include <subg_phy_cc13x4.h>

static K_SEM_DEFINE(rx_sem, 0, 1);
static bool quiet;
static uint32_t rx_count;
static int32_t rx_rssi_sum;

static void rx_notify(void)
{
	k_sem_give(&rx_sem);
}

static void rx_thread(void *a, void *b, void *c)
{
	static struct subg_phy_frame f;

	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);

	for (;;) {
		k_sem_take(&rx_sem, K_FOREVER);
		while (subg_phy_rx_read(&f)) {
			rx_count++;
			rx_rssi_sum += f.rssi;
			if (quiet) {
				continue;
			}
			printk("rx len %u rssi %d fcs %u rat %u:", f.len, f.rssi, f.fcs_len,
			       (unsigned int)f.rat);
			for (uint8_t i = 0; i < f.len; i++) {
				printk(" %02x", f.payload[i]);
			}
			printk("\n");
		}
	}
}

K_THREAD_DEFINE(rx_tid, 2048, rx_thread, NULL, NULL, NULL, 7, 0, 0);

static int cmd_open(const struct shell *sh, size_t argc, char **argv)
{
	int rc = subg_phy_open(rx_notify);

	shell_print(sh, "open %d", rc);
	return 0;
}

static int cmd_ch(const struct shell *sh, size_t argc, char **argv)
{
	int ch = atoi(argv[1]);
	int rc = subg_phy_set_channel((uint8_t)ch);

	shell_print(sh, "ch %d (%u kHz) rc %d status 0x%04x", ch,
		    SUBG_PHY_CHANNEL_BASE_KHZ + ch * SUBG_PHY_CHANNEL_SPACING_KHZ, rc,
		    subg_phy_last_status());
	return 0;
}

static int cmd_rx(const struct shell *sh, size_t argc, char **argv)
{
	if (strcmp(argv[1], "on") == 0) {
		shell_print(sh, "rx on %d", subg_phy_rx_start());
	} else {
		subg_phy_rx_stop();
		shell_print(sh, "rx off");
	}
	return 0;
}

static int cmd_tx(const struct shell *sh, size_t argc, char **argv)
{
	static uint8_t buf[SUBG_PHY_MAX_PAYLOAD];
	size_t len = hex2bin(argv[1], strlen(argv[1]), buf, sizeof(buf));
	int rc;

	if (len == 0) {
		shell_error(sh, "bad hex");
		return -EINVAL;
	}
	rc = subg_phy_tx(buf, (uint8_t)len, false);
	shell_print(sh, "tx len %u rc %d status 0x%04x", (unsigned int)len, rc,
		    subg_phy_last_status());
	return 0;
}

static int cmd_txn(const struct shell *sh, size_t argc, char **argv)
{
	static uint8_t buf[SUBG_PHY_MAX_PAYLOAD];
	int n = atoi(argv[1]);
	int len = atoi(argv[2]);
	int gap = (argc > 3) ? atoi(argv[3]) : 10;
	int ok = 0;

	if (n < 1 || len < 3 || len > SUBG_PHY_MAX_PAYLOAD) {
		shell_error(sh, "n >= 1, len 3..%d", SUBG_PHY_MAX_PAYLOAD);
		return -EINVAL;
	}
	for (int i = 0; i < len; i++) {
		buf[i] = (uint8_t)i;
	}
	for (int i = 0; i < n; i++) {
		buf[0] = (uint8_t)(i & 0xff);
		buf[1] = (uint8_t)(i >> 8);
		if (subg_phy_tx(buf, (uint8_t)len, false) == 0) {
			ok++;
		}
		k_msleep(gap);
	}
	shell_print(sh, "txn sent %d ok %d last status 0x%04x", n, ok, subg_phy_last_status());
	return 0;
}

static int cmd_rssi(const struct shell *sh, size_t argc, char **argv)
{
	shell_print(sh, "rssi %d", subg_phy_rssi());
	return 0;
}

static int cmd_cca(const struct shell *sh, size_t argc, char **argv)
{
	int thr = (argc > 1) ? atoi(argv[1]) : -80;
	bool clear = subg_phy_channel_clear((int8_t)thr);

	shell_print(sh, "cca thr %d: %s status 0x%04x", thr, clear ? "clear" : "busy",
		    subg_phy_last_status());
	return 0;
}

static int cmd_cw(const struct shell *sh, size_t argc, char **argv)
{
	int rc;

	if (strcmp(argv[1], "off") == 0) {
		rc = subg_phy_tone(false, false);
	} else {
		rc = subg_phy_tone(true, strcmp(argv[1], "mod") == 0);
	}
	shell_print(sh, "cw %s rc %d", argv[1], rc);
	return 0;
}

static int cmd_power(const struct shell *sh, size_t argc, char **argv)
{
	if (argc > 1) {
		shell_print(sh, "set rc %d", subg_phy_set_tx_power((int8_t)atoi(argv[1])));
	}
	shell_print(sh, "power %d dBm", subg_phy_get_tx_power());
	return 0;
}

static int cmd_stats(const struct shell *sh, size_t argc, char **argv)
{
	struct subg_phy_stats st;

	subg_phy_get_stats(&st);
	shell_print(sh, "core: ok %u nok %u ignored %u stopped %u buffull %u lastrssi %d",
		    st.rx_ok, st.rx_nok, st.rx_ignored, st.rx_stopped, st.rx_buf_full,
		    st.last_rssi);
	shell_print(sh, "phy: delivered %u parse_err %u tx_ok %u tx_fail %u", st.sw_delivered,
		    st.sw_parse_err, st.tx_ok, st.tx_fail);
	shell_print(sh, "app: rx %u avg_rssi %d", (unsigned int)rx_count,
		    rx_count ? (int)(rx_rssi_sum / (int32_t)rx_count) : 0);
	if (argc > 1 && strcmp(argv[1], "clear") == 0) {
		rx_count = 0;
		rx_rssi_sum = 0;
	}
	return 0;
}

static int cmd_quiet(const struct shell *sh, size_t argc, char **argv)
{
	quiet = (strcmp(argv[1], "on") == 0);
	shell_print(sh, "quiet %s", quiet ? "on" : "off");
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(radio_cmds,
	SHELL_CMD_ARG(open, NULL, "RF_open", cmd_open, 1, 0),
	SHELL_CMD_ARG(ch, NULL, "<0-24>", cmd_ch, 2, 0),
	SHELL_CMD_ARG(rx, NULL, "on|off", cmd_rx, 2, 0),
	SHELL_CMD_ARG(tx, NULL, "<hex>", cmd_tx, 2, 0),
	SHELL_CMD_ARG(txn, NULL, "<n> <len> [gap_ms]", cmd_txn, 3, 1),
	SHELL_CMD_ARG(rssi, NULL, "RSSI now", cmd_rssi, 1, 0),
	SHELL_CMD_ARG(cca, NULL, "[threshold dBm]", cmd_cca, 1, 1),
	SHELL_CMD_ARG(cw, NULL, "on|mod|off", cmd_cw, 2, 0),
	SHELL_CMD_ARG(power, NULL, "[dBm]", cmd_power, 1, 1),
	SHELL_CMD_ARG(stats, NULL, "[clear]", cmd_stats, 1, 1),
	SHELL_CMD_ARG(quiet, NULL, "on|off", cmd_quiet, 2, 0),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(radio, &radio_cmds, "sub-GHz radio bring-up", NULL);

int main(void)
{
	printk("radio_ping: type 'radio open', 'radio ch 8', 'radio rx on'\n");
	return 0;
}
