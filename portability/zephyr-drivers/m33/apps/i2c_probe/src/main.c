/* I2C probe: scan, then read the manufacturer id of the Education BoosterPack's light sensor (0x44, register 0x7E, expect 0x5449).
 * Each step prints before it runs, so the last line before silence is where a read hangs.
 */
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/sys/printk.h>

#define BUS DT_ALIAS(i2c_probe)

int main(void)
{
	const struct device *bus = DEVICE_DT_GET(BUS);
	uint8_t id[2] = {0};
	int rc;

	printk("i2c_probe start\n");
	if (!device_is_ready(bus)) {
		printk("bus not ready\n");
		return 0;
	}
	for (uint8_t a = 0x08; a < 0x78; a++) {
		uint8_t dummy;

		rc = i2c_read(bus, &dummy, 1, a);
		if (rc == 0) {
			printk("ack at 0x%02x\n", a);
		}
	}
	printk("scan done\n");
	uint8_t reg = 0x7e;

	printk("write reg\n");
	rc = i2c_write(bus, &reg, 1, 0x44);
	printk("write rc=%d\n", rc);
	printk("read 2\n");
	rc = i2c_read(bus, id, 2, 0x44);
	printk("read rc=%d id=%02x%02x\n", rc, id[0], id[1]);
	printk("write_read\n");
	rc = i2c_write_read(bus, 0x44, &reg, 1, id, 2);
	printk("write_read rc=%d id=%02x%02x\n", rc, id[0], id[1]);
	printk("done\n");
	return 0;
}
