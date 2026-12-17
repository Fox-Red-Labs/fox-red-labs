/* SPDX-License-Identifier: BSD-3-Clause */
/* Host test for the virtual FAT16 volume: cc -std=c99 -Wall -Wextra -I../uf2lib test_uf2fs.c ../uf2lib/uf2.c ../uf2lib/uf2fs.c
   Reads the volume the way a host does (boot sector, FAT chain, directory, file bytes) and checks CURRENT.UF2 re-parses. */
#include <stdio.h>
#include <string.h>
#include "uf2.h"
#include "uf2fs.h"
static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint8_t flash[0x20000];
static void rd(void *c, uint32_t a, uint8_t *d, uint32_t n) { (void) c; memcpy(d, flash + a, n); }
static uint32_t r16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t r32(const uint8_t *p) { return r16(p) | (r16(p + 2) << 16); }
int main(void) {
  static const uf2_layout_t L = {0x4000, 0x1FC00, 0x20000, 0x41C00000, 0x41C00200, 0xA691D60Du};
  for (uint32_t i = 0; i < sizeof flash; i++) flash[i] = (uint8_t) (i * 7 + (i >> 8));
  uf2fs_t fs = {"G5187BOOT", "UF2 Bootloader test\r\nModel: x\r\n", "<html></html>\r\n", 0xA691D60Du, 0x4000, 10 * 256, 0, rd};
  uint8_t s[512], fat[512 * 32], root[512];
  uf2fs_read_sector(&fs, 0, s);
  CHECK(r16(s + 11) == 512 && s[13] == 1 && s[16] == 2 && r16(s + 19) == UF2FS_SECTORS && r16(s + 22) == 32 && s[510] == 0x55 && s[511] == 0xAA);
  CHECK(memcmp(s + 43, "G5187BOOT  ", 11) == 0 && memcmp(s + 54, "FAT16   ", 8) == 0);
  uint32_t data_clusters = (UF2FS_SECTORS - 1 - 2 * r16(s + 22) - r16(s + 17) * 32 / 512) ; CHECK(data_clusters >= 4085 && data_clusters < 65525);   /* FAT16 */
  for (int i = 0; i < 32; i++) uf2fs_read_sector(&fs, 1 + i, fat + 512 * i);
  uint8_t fat1[512]; uf2fs_read_sector(&fs, 33, fat1); CHECK(memcmp(fat1, fat, 512) == 0);                      /* second FAT is a copy */
  uf2fs_read_sector(&fs, 65, root);
  CHECK(root[11] == 0x08 && memcmp(root, "G5187BOOT  ", 11) == 0);
  CHECK(memcmp(root + 32, "INFO_UF2TXT", 11) == 0 && r16(root + 32 + 26) == 2 && r32(root + 32 + 28) == strlen(fs.info_txt));
  CHECK(memcmp(root + 64, "INDEX   HTM", 11) == 0 && r16(root + 64 + 26) == 3);
  CHECK(memcmp(root + 96, "CURRENT UF2", 11) == 0 && r16(root + 96 + 26) == 4 && r32(root + 96 + 28) == 10 * 512);
  /* follow the FAT chain of CURRENT.UF2 and re-parse each sector */
  uint32_t c = 4, n = 0; uint8_t sec[512]; uf2_block_t o; int ok = 1;
  while (c < 0xFFF8 && n < 100) {
    uf2fs_read_sector(&fs, 69 + c - 2, sec);
    if (uf2_parse(sec, 512, &L, &o) != UF2_OK || o.block_no != n || o.num_blocks != 10 || o.target_addr != 0x4000 + 256 * n || memcmp(o.data, flash + o.target_addr, 256)) ok = 0;
    n++; c = r16(fat + 2 * c);
  }
  CHECK(n == 10 && ok && c == 0xFFFF);
  uf2fs_read_sector(&fs, 69, sec); CHECK(memcmp(sec, fs.info_txt, strlen(fs.info_txt)) == 0);
  uf2fs_read_sector(&fs, 70, sec); CHECK(memcmp(sec, fs.index_htm, strlen(fs.index_htm)) == 0);
  fs.cur_bytes = 0; uf2fs_read_sector(&fs, 65, root); CHECK(r16(root + 96 + 26) == 0 && r32(root + 96 + 28) == 0);   /* no application: empty file */
  printf("%d of %d checks passed\n", checks - fails, checks);
  return fails ? 1 : 0;
}
