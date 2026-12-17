/* Nordic UART Service (NUS) bridge for the LP-EM-CC35X1.
 * Bytes a central writes to the RX characteristic are (1) sent back as notifications on the TX characteristic and
 * (2) written raw to the UART console. Based on Zephyr's samples/bluetooth/peripheral_nus (Apache-2.0, Croxel).
 * Wi-Fi is never started by this program: the Bluetooth controller driver of this chip loads the radio firmware
 * through the Wi-Fi driver, and nothing here scans, joins or opens a socket. */
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/sys/ring_buffer.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/services/nus.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/fs/nvs.h>
#include <zephyr/storage/flash_map.h>

#define NAME CONFIG_BT_DEVICE_NAME

/* The radio driver mounts an NVS store on the "wifi-nvs" partition (32 kB, at the start of the flash2 node) before main() and
 * fails the radio start-up when the store holds bytes a previous image left there (mount error -45). This runs one step earlier: if the store does not mount, it erases
 * that one partition, which the board's own device tree gives to this image. Nothing else on the flash is touched. */
static int nvs_prepare(void)
{
	const struct device *fd = DEVICE_DT_GET(DT_NODELABEL(flash2));
	struct nvs_fs fs = { .flash_device = fd, .offset = 0, .sector_size = 4096, .sector_count = 8 };

	if (!device_is_ready(fd) || nvs_mount(&fs) == 0) {
		return 0;
	}
	printk("[nus] wifi-nvs does not mount, erasing its 32 kB: %d\r\n", flash_erase(fd, 0, 0x8000));
	return 0;
}
SYS_INIT(nvs_prepare, POST_KERNEL, 59);

static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA(BT_DATA_NAME_COMPLETE, NAME, sizeof(NAME) - 1),
};
static const struct bt_data sd[] = {
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, BT_UUID_NUS_SRV_VAL),
};

RING_BUF_DECLARE(echo_rb, 8192);
RING_BUF_DECLARE(con_rb, 4096);
static const struct device *con_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_console));
static struct bt_conn *cur;
static volatile bool notif_on;
static volatile uint32_t rx_total, echo_total, echo_drop, con_total, con_drop;
static volatile uint32_t mtu_seen;

static void notif_enabled(bool enabled, void *ctx)
{
	notif_on = enabled;
}

static void received(struct bt_conn *conn, const void *data, uint16_t len, void *ctx)
{
	uint32_t n = ring_buf_put(&echo_rb, data, len);
	rx_total += len;
	echo_drop += len - n;
	n = ring_buf_put(&con_rb, data, len);
	con_drop += len - n;
	mtu_seen = bt_gatt_get_mtu(conn);
}

static struct bt_nus_cb nus_cb = { .notif_enabled = notif_enabled, .received = received };

static void connected(struct bt_conn *conn, uint8_t err)
{
	if (err) {
		return;
	}
	cur = bt_conn_ref(conn);
	rx_total = echo_total = echo_drop = con_total = con_drop = 0;
	ring_buf_reset(&echo_rb);
	ring_buf_reset(&con_rb);
	/* ask for 15 ms, the smallest interval a Mac central accepts */
	bt_conn_le_param_update(conn, BT_LE_CONN_PARAM(12, 12, 0, 400));
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	printk("\r\n[nus] disconnected reason 0x%02x rx=%u echoed=%u echo_drop=%u console=%u console_drop=%u\r\n",
	       reason, rx_total, echo_total, echo_drop, con_total, con_drop);
	if (cur) {
		bt_conn_unref(cur);
		cur = NULL;
	}
	notif_on = false;
}

static void le_param(struct bt_conn *conn, uint16_t interval, uint16_t latency, uint16_t timeout)
{
	printk("[nus] conn interval %u x 1.25 ms, latency %u, mtu %u\r\n", interval, latency, bt_gatt_get_mtu(conn));
}

BT_CONN_CB_DEFINE(conn_cb) = {
	.connected = connected, .disconnected = disconnected, .le_param_updated = le_param,
};

static void adv_start(void)
{
	int err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
	printk("[nus] advertising %s (%d)\r\n", NAME, err);
}

static void echo_thread(void *a, void *b, void *c)
{
	uint8_t buf[244];
	for (;;) {
		struct bt_conn *conn = cur;
		if (!conn || !notif_on) {
			k_msleep(5);
			continue;
		}
		uint16_t mtu = bt_gatt_get_mtu(conn);
		uint32_t max = mtu > 3 ? mtu - 3 : 20;
		if (max > sizeof(buf)) {
			max = sizeof(buf);
		}
		uint32_t n = ring_buf_peek(&echo_rb, buf, max);
		if (!n) {
			k_msleep(1);
			continue;
		}
		int err = bt_nus_send(conn, buf, n);
		if (err == 0) {
			ring_buf_get(&echo_rb, NULL, n);
			echo_total += n;
		} else {
			k_msleep(1); /* out of buffers or link busy: retry the same bytes */
		}
	}
}

static void console_thread(void *a, void *b, void *c)
{
	uint8_t ch;
	for (;;) {
		if (ring_buf_get(&con_rb, &ch, 1)) {
			uart_poll_out(con_dev, ch);
			con_total++;
		} else {
			k_msleep(2);
		}
	}
}

K_THREAD_DEFINE(echo_tid, 2048, echo_thread, NULL, NULL, NULL, 7, 0, 0);
K_THREAD_DEFINE(con_tid, 1024, console_thread, NULL, NULL, NULL, 10, 0, 0);

int main(void)
{
	printk("\r\nFRL NUS bridge, LP-EM-CC35X1\r\n");
	bt_nus_cb_register(&nus_cb, NULL);
	int err = bt_enable(NULL);
	if (err) {
		printk("[nus] bt_enable failed %d\r\n", err);
		return err;
	}
	printk("[nus] ready\r\n");
	adv_start();
	for (;;) {
		k_sleep(K_SECONDS(1));
		if (!cur) {
			static int idle;
			if (!(idle++ % 1) && bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad), sd,
							     ARRAY_SIZE(sd)) == 0) {
				printk("[nus] advertising %s\r\n", NAME);
			}
		}
	}
	return 0;
}
