/* SPDX-License-Identifier: BSD-3-Clause */
/* Write the virtual volume as a 4 MB raw image, with a fake application in the flash model: dump_vol <out.img> <app.bin>.
   cc -std=c99 -I../uf2lib dump_vol.c ../uf2lib/uf2.c ../uf2lib/uf2fs.c -o dump_vol */
#include <stdio.h>
#include <string.h>
#include "uf2.h"
#include "uf2fs.h"
static uint8_t flash[0x20000];
static void rd(void *c, uint32_t a, uint8_t *d, uint32_t n) { (void) c; memcpy(d, flash + a, n); }
int main(int argc, char **argv) {
  if (argc < 3) return 2;
  memset(flash, 0xFF, sizeof flash);
  FILE *f = fopen(argv[2], "rb"); size_t n = f ? fread(flash + 0x4000, 1, 0x1BC00, f) : 0; if (f) fclose(f);
  uf2fs_t fs = {"G5187BOOT", "UF2 Bootloader test\r\n", "<html></html>\r\n", 0xA691D60Du, 0x4000, (uint32_t) ((n + 255) & ~255u), 0, rd};
  FILE *o = fopen(argv[1], "wb"); uint8_t s[512];
  for (uint32_t i = 0; i < UF2FS_SECTORS; i++) { uf2fs_read_sector(&fs, i, s); fwrite(s, 1, 512, o); }
  fclose(o); return 0;
}
