/*
 * Boundary pass for a Zephyr flash driver: erase and write at the first and last sector of the storage partition,
 * a write that crosses a sector boundary, a write onto an unerased word, out-of-range and unaligned requests,
 * and the time of one sector erase and one word write. Prints one line per check and a RESULT line.
 * Touches only the storage partition.
 */
#include <errno.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/storage/flash_map.h>

#define PART  storage_partition
#define PID   FIXED_PARTITION_ID(PART)
#define POFF  FIXED_PARTITION_OFFSET(PART)
#define PSIZE FIXED_PARTITION_SIZE(PART)
#define DEV   FIXED_PARTITION_DEVICE(PART)

static int pass, fail;

static void check(const char *name, bool ok, int rc)
{
	printk("%s %s rc=%d\n", ok ? "PASS" : "FAIL", name, rc);
	if (ok) { pass++; } else { fail++; }
}

static bool all_ff(const uint8_t *b, size_t n)
{
	for (size_t i = 0; i < n; i++) { if (b[i] != 0xff) { return false; } }
	return true;
}

static uint32_t us_since(uint32_t t0)
{
	return (uint32_t)k_cyc_to_ns_floor64(k_cycle_get_32() - t0) / 1000U;
}

int main(void)
{
	const struct device *dev = DEV;
	const struct flash_area *fa;
	struct flash_pages_info first, last;
	static uint8_t wr[64], rd[64];
	size_t ws = flash_get_write_block_size(dev);
	int rc;

	printk("\nFLASHTEST start %s\n", CONFIG_BOARD_TARGET);
	rc = flash_area_open(PID, &fa);
	check("open storage_partition", rc == 0, rc);
	if (rc) { goto done; }
	printk("INFO partition offset 0x%x size 0x%x write_block %u erase_value 0x%02x\n",
	       (unsigned)POFF, (unsigned)PSIZE, (unsigned)ws,
	       (unsigned)flash_get_parameters(dev)->erase_value);
	rc = flash_get_page_info_by_offs(dev, POFF, &first);
	check("page info first", rc == 0, rc);
	rc = flash_get_page_info_by_offs(dev, POFF + PSIZE - 1, &last);
	check("page info last", rc == 0, rc);
	printk("INFO first sector start 0x%lx size %u, last sector start 0x%lx size %u\n",
	       (long)first.start_offset, (unsigned)first.size, (long)last.start_offset, (unsigned)last.size);
	size_t sec = first.size;

	for (size_t i = 0; i < sizeof(wr); i++) { wr[i] = (uint8_t)(0xA0 + i); }

	/* first sector of the partition */
	uint32_t t0 = k_cycle_get_32();
	rc = flash_area_erase(fa, 0, sec);
	uint32_t te = us_since(t0);
	check("erase first sector", rc == 0, rc);
	printk("TIME erase_sector_us %u\n", (unsigned)te);
	rc = flash_area_read(fa, 0, rd, sizeof(rd));
	check("first sector reads 0xff", rc == 0 && all_ff(rd, sizeof(rd)), rc);
	t0 = k_cycle_get_32();
	rc = flash_area_write(fa, 0, wr, ws);
	uint32_t tw = us_since(t0);
	check("write one word at partition start", rc == 0, rc);
	printk("TIME write_word_us %u\n", (unsigned)tw);
	memset(rd, 0, sizeof(rd));
	rc = flash_area_read(fa, 0, rd, ws);
	check("read back word at start", rc == 0 && memcmp(rd, wr, ws) == 0, rc);

	/* last sector of the partition, last word in it */
	rc = flash_area_erase(fa, PSIZE - sec, sec);
	check("erase last sector", rc == 0, rc);
	rc = flash_area_write(fa, PSIZE - ws, wr, ws);
	check("write last word of partition", rc == 0, rc);
	memset(rd, 0, sizeof(rd));
	rc = flash_area_read(fa, PSIZE - ws, rd, ws);
	check("read back last word", rc == 0 && memcmp(rd, wr, ws) == 0, rc);

	/* crossing a sector boundary: second and third sector of the partition */
	rc = flash_area_erase(fa, sec, 2 * sec);
	check("erase two sectors", rc == 0, rc);
	rc = flash_area_write(fa, 2 * sec - 32, wr, 64);
	check("write 64 bytes across a sector boundary", rc == 0, rc);
	memset(rd, 0, sizeof(rd));
	rc = flash_area_read(fa, 2 * sec - 32, rd, 64);
	check("read back across boundary", rc == 0 && memcmp(rd, wr, 64) == 0, rc);

	/* write onto an unerased word: different data, then the same data again */
	uint8_t other[16];
	for (size_t i = 0; i < sizeof(other); i++) { other[i] = (uint8_t)~wr[i]; }
	rc = flash_area_write(fa, 0, other, ws);
	printk("INFO write different data onto programmed word: rc=%d\n", rc);
	memset(rd, 0, sizeof(rd));
	(void)flash_area_read(fa, 0, rd, ws);
	printk("INFO word before: ");
	for (size_t i = 0; i < ws; i++) { printk("%02x", wr[i]); }
	printk(" tried: ");
	for (size_t i = 0; i < ws; i++) { printk("%02x", other[i]); }
	printk(" after: ");
	for (size_t i = 0; i < ws; i++) { printk("%02x", rd[i]); }
	printk(" (AND of the two: ");
	for (size_t i = 0; i < ws; i++) { printk("%02x", wr[i] & other[i]); }
	printk(")\n");
	check("write onto unerased word with different data is refused (rc<0)", rc < 0, rc);
	memset(rd, 0, sizeof(rd));
	(void)flash_area_read(fa, 0, rd, ws);
	check("word unchanged after refused write", memcmp(rd, wr, ws) == 0, 0);
	rc = flash_area_write(fa, 0, wr, ws);
	printk("INFO write same data onto programmed word: rc=%d\n", rc);

	/* request errors */
	rc = flash_area_write(fa, 3, wr, ws);
	check("unaligned write offset rejected", rc < 0, rc);
	rc = flash_area_write(fa, 0, wr, ws - 1);
	check("unaligned write length rejected", rc < 0, rc);
	rc = flash_area_erase(fa, 4, sec);
	check("unaligned erase rejected", rc < 0, rc);
	rc = flash_area_write(fa, PSIZE - ws, wr, 2 * ws);
	check("write past end of partition rejected", rc < 0, rc);
	rc = flash_area_read(fa, PSIZE - 4, rd, 8);
	check("read past end of partition rejected", rc < 0, rc);
	rc = flash_read(dev, 0x7ffffff0, rd, 16);
	check("read past end of flash rejected", rc < 0, rc);

	/* timing, two ways: per call with the cycle counter, and 20 calls in a row with the uptime clock */
	{
		uint32_t tb = 0, tp = 0, tpw = 0;
		for (int i = 0; i < 4; i++) {
			t0 = k_cycle_get_32(); (void)flash_area_erase(fa, 0, sec); tb = us_since(t0);
			t0 = k_cycle_get_32(); (void)flash_area_write(fa, 0, wr, ws); tpw = us_since(t0);
			t0 = k_cycle_get_32(); (void)flash_area_erase(fa, 0, sec); tp = us_since(t0);
			printk("TIME run%d erase_blank_us %u write_word_us %u erase_programmed_us %u\n", i, (unsigned)tb, (unsigned)tpw, (unsigned)tp);
		}
		int64_t u0 = k_uptime_ticks();
		for (int i = 0; i < 20; i++) {
			(void)flash_area_write(fa, 0, wr, ws);
			(void)flash_area_erase(fa, 0, sec);
		}
		int64_t du = k_ticks_to_us_floor64(k_uptime_ticks() - u0);
		printk("TIME 20x(write word + erase sector) uptime clock total_us %lld, per pair us %lld; cycles/s %u ticks/s %u\n",
		       du, du / 20, (unsigned)sys_clock_hw_cycles_per_sec(), (unsigned)CONFIG_SYS_CLOCK_TICKS_PER_SEC);
	}

	/* leave the partition erased (or, for the second-way read, with the odd word in place) */
#ifdef NO_FINAL_ERASE
	rc = flash_area_erase(fa, 0, sec);
	rc = flash_area_write(fa, 0, wr, ws);
	rc = flash_area_write(fa, 0, other, ws);
	printk("INFO NO_FINAL_ERASE: left sector 0 with word programmed then overwritten, rc=%d\n", rc);
	goto done;
#endif
	rc = flash_area_erase(fa, 0, PSIZE);
	check("erase whole partition", rc == 0, rc);
	memset(rd, 0, sizeof(rd));
	rc = flash_area_read(fa, PSIZE - sizeof(rd), rd, sizeof(rd));
	check("partition end reads 0xff", rc == 0 && all_ff(rd, sizeof(rd)), rc);
	flash_area_close(fa);
done:
	printk("RESULT %s pass=%d fail=%d\n", fail == 0 ? "PASS" : "FAIL", pass, fail);
	while (1) { k_sleep(K_SECONDS(10)); }
	return 0;
}
