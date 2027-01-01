/*
 * One question: on a part with a 16-byte (128-bit) flash word, is an 8-byte write to an address ending in 8
 * stored correctly, and does it leave the other half of the word alone?
 * Touches only the first two sectors of the storage partition. Leaves them written, so a debugger can read them.
 */
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/storage/flash_map.h>

#define PART  storage_partition
#define POFF  FIXED_PARTITION_OFFSET(PART)
#define DEV   FIXED_PARTITION_DEVICE(PART)
#define SECT  1024

static int pass, fail;

static void check(const char *name, bool ok, int rc)
{
	printk("%s %s rc=%d\n", ok ? "PASS" : "FAIL", name, rc);
	if (ok) { pass++; } else { fail++; }
}

static void dump(const char *tag, off_t off, size_t n)
{
	uint8_t b[64];

	if (flash_read(DEV, off, b, n)) { printk("DUMP %s read error\n", tag); return; }
	printk("DUMP %s 0x%05lx:", tag, (long)off);
	for (size_t i = 0; i < n; i++) { printk("%s%02x", (i % 8) ? "" : " ", b[i]); }
	printk("\n");
}

static void fill(uint8_t *p, uint8_t seed)
{
	for (int i = 0; i < 8; i++) { p[i] = (uint8_t)(seed + i * 0x11); }
}

static bool is_ff(const uint8_t *b, size_t n)
{
	for (size_t i = 0; i < n; i++) { if (b[i] != 0xff) { return false; } }
	return true;
}

int main(void)
{
	const struct device *dev = DEV;
	uint8_t p1[8], p2[8], p3[8], p4[8], rd[64], big[64];
	static uint8_t sec[SECT], back[SECT];
	int rc, bad = 0, first_bad = -1;

	fill(p1, 0x21); fill(p2, 0x42); fill(p3, 0x63); fill(p4, 0x84);
	printk("\nWORD8 start %s partition 0x%x write_block %u\n", CONFIG_BOARD_TARGET,
	       (unsigned)POFF, (unsigned)flash_get_write_block_size(dev));

	rc = flash_erase(dev, POFF, 2 * SECT);
	check("erase two sectors", rc == 0, rc);
	rc = flash_read(dev, POFF, back, SECT);
	check("sector 0 reads erased", rc == 0 && is_ff(back, SECT), rc);

	/* A: only the half at an address ending in 8 */
	rc = flash_write(dev, POFF + 0x08, p1, 8);
	check("A write 8 bytes at +0x08", rc == 0, rc);
	dump("A", POFF, 32);
	rc = flash_read(dev, POFF, rd, 32);
	check("A +0x08 holds the data", rc == 0 && !memcmp(rd + 8, p1, 8), rc);
	check("A +0x00 still erased", rc == 0 && is_ff(rd, 8), rc);
	check("A +0x10..+0x1f still erased", rc == 0 && is_ff(rd + 16, 16), rc);

	/* B: then the lower half of the same 16-byte word */
	rc = flash_write(dev, POFF + 0x00, p2, 8);
	check("B write 8 bytes at +0x00", rc == 0, rc);
	dump("B", POFF, 32);
	rc = flash_read(dev, POFF, rd, 16);
	check("B +0x00 holds its data", rc == 0 && !memcmp(rd, p2, 8), rc);
	check("B +0x08 unchanged", rc == 0 && !memcmp(rd + 8, p1, 8), rc);

	/* C: lower half first, then the half ending in 8 */
	rc = flash_write(dev, POFF + 0x10, p4, 8);
	check("C write 8 bytes at +0x10", rc == 0, rc);
	rc = flash_write(dev, POFF + 0x18, p3, 8);
	check("C write 8 bytes at +0x18", rc == 0, rc);
	dump("C", POFF + 0x10, 16);
	rc = flash_read(dev, POFF + 0x10, rd, 16);
	check("C both halves hold their data", rc == 0 && !memcmp(rd, p4, 8) && !memcmp(rd + 8, p3, 8), rc);

	/* D: 64 bytes in one call, starting at an address ending in 8 */
	for (int i = 0; i < 64; i++) { big[i] = (uint8_t)(0xa0 ^ (i * 7)); }
	rc = flash_write(dev, POFF + 0x48, big, 64);
	check("D write 64 bytes at +0x48", rc == 0, rc);
	rc = flash_read(dev, POFF + 0x40, rd, 8);
	check("D +0x40 still erased", rc == 0 && is_ff(rd, 8), rc);
	rc = flash_read(dev, POFF + 0x48, rd, 64);
	check("D 64 bytes read back equal", rc == 0 && !memcmp(rd, big, 64), rc);
	dump("D", POFF + 0x40, 32);

	/* E: a whole sector, one 8-byte word a call, the halves ending in 8 first */
	for (int i = 0; i < SECT; i++) { sec[i] = (uint8_t)((i * 13 + (i >> 3) * 5 + 1) | 0x01) & 0x7f; }
	rc = 0;
	for (int half = 1; half >= 0 && rc == 0; half--) {
		for (int w = half; w < SECT / 8 && rc == 0; w += 2) {
			rc = flash_write(dev, POFF + SECT + w * 8, sec + w * 8, 8);
		}
	}
	check("E 128 single-word writes, 8-ending halves first", rc == 0, rc);
	rc = flash_read(dev, POFF + SECT, back, SECT);
	for (int w = 0; w < SECT / 8; w++) {
		if (memcmp(back + w * 8, sec + w * 8, 8)) { bad++; if (first_bad < 0) { first_bad = w; } }
	}
	printk("INFO E words that differ: %d of %d, first %d\n", bad, SECT / 8, first_bad);
	check("E sector reads back equal", rc == 0 && bad == 0, rc);
	dump("E", POFF + SECT, 32);

	printk("RESULT %s pass=%d fail=%d\n", fail ? "FAIL" : "PASS", pass, fail);
	return 0;
}
