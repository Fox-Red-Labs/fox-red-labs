/* Host test: the RAM disk refuses a sector range that wraps, an empty range and a missing buffer (Codex review 2026-12-08, item 14).
 * Without the fix, sector 0xFFFFFFFF with count 2 passed the old check (sector + count wrapped to 1) and wrote outside the array. */
#include <stdio.h>
#include "ram_diskio.h"

static int fails;
#define EXPECT(what, got, want) do { int g_ = (int)(got); if (g_ != (int)(want)) { printf("RAMDISK_BOUNDS FAIL %s: got %d want %d\n", what, g_, (int)(want)); fails++; } } while (0)

int main(void) {
  static uint8_t b[1024]; DWORD n = 0;
  const Diskio_drvTypeDef *d = &RAMDISK_Driver;
  d->disk_initialize(0);
  EXPECT("read wraps", d->disk_read(0, b, 0xFFFFFFFFu, 2), RES_PARERR);
  EXPECT("write wraps", d->disk_write(0, b, 0xFFFFFFFFu, 2), RES_PARERR);
  EXPECT("read past the end", d->disk_read(0, b, FR_RAMDISK_SECTORS, 1), RES_PARERR);
  EXPECT("read count too big", d->disk_read(0, b, 1, FR_RAMDISK_SECTORS), RES_PARERR);
  EXPECT("count zero", d->disk_read(0, b, 0, 0), RES_PARERR);
  EXPECT("no buffer", d->disk_write(0, 0, 0, 1), RES_PARERR);
  EXPECT("last sector reads", d->disk_read(0, b, FR_RAMDISK_SECTORS - 1, 1), RES_OK);
  EXPECT("whole disk writes", d->disk_write(0, b, 0, 1), RES_OK);
  EXPECT("ioctl without a buffer", d->disk_ioctl(0, GET_SECTOR_COUNT, 0), RES_PARERR);
  EXPECT("sector count", d->disk_ioctl(0, GET_SECTOR_COUNT, &n), RES_OK); EXPECT("sector count value", n, FR_RAMDISK_SECTORS);
  printf("RAMDISK_BOUNDS %s\n", fails ? "FAIL" : "PASS");
  return fails ? 1 : 0;
}
