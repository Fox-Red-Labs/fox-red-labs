/* SPDX-License-Identifier: BSD-3-Clause */
#include <string.h>
#include "uf2.h"
#include "uf2fs.h"

#define RESERVED   1u
#define FAT_SECS   ((UF2FS_SECTORS * 2u + 511u) / 512u)       /* 32 */
#define START_FAT0 RESERVED
#define START_FAT1 (START_FAT0 + FAT_SECS)
#define START_ROOT (START_FAT1 + FAT_SECS)
#define ROOT_SECS  4u
#define START_DATA (START_ROOT + ROOT_SECS)
#define DATE       0x5D8Eu                                     /* 2026-12-14 */

static void w16(uint8_t *p, uint32_t v) { p[0] = (uint8_t) v; p[1] = (uint8_t) (v >> 8); }
static void w32(uint8_t *p, uint32_t v) { w16(p, v); w16(p + 2, v >> 16); }
static uint32_t slen(const char *s) { return (uint32_t) strlen(s); }

uint32_t uf2fs_current_size(const uf2fs_t *fs) { return fs->cur_bytes * 2u; }
static uint32_t cur_clusters(const uf2fs_t *fs) { return fs->cur_bytes / 256u; }   /* one 512-byte sector per 256-byte block */

static void dirent(uint8_t *e, const char *name11, uint8_t attr, uint32_t cluster, uint32_t size) {
  memset(e, 0, 32); memcpy(e, name11, 11); e[11] = attr;
  w16(e + 24, DATE); w16(e + 22, 0); w16(e + 26, cluster); w32(e + 28, size);
  if (attr != 0x08) { w16(e + 16, DATE); w16(e + 18, DATE); }
}

void uf2fs_read_sector(const uf2fs_t *fs, uint32_t lba, uint8_t *b) {
  memset(b, 0, 512);
  if (lba == 0) {
    static const uint8_t jmp[3] = {0xEB, 0x3C, 0x90};
    memcpy(b, jmp, 3); memcpy(b + 3, "UF2 UF2 ", 8);
    w16(b + 11, 512); b[13] = 1; w16(b + 14, RESERVED); b[16] = 2; w16(b + 17, ROOT_SECS * 16u);
    w16(b + 19, UF2FS_SECTORS); b[21] = 0xF8; w16(b + 22, FAT_SECS); w16(b + 24, 1); w16(b + 26, 1);
    b[36] = 0x80; b[38] = 0x29; w32(b + 39, 0x00420042u);
    memset(b + 43, ' ', 11); memcpy(b + 43, fs->label, slen(fs->label) > 11 ? 11 : slen(fs->label));
    memcpy(b + 54, "FAT16   ", 8); b[510] = 0x55; b[511] = 0xAA;
  } else if (lba < START_ROOT) {                                 /* either FAT: 16-bit entries, same content */
    uint32_t fi = (lba - START_FAT0) % FAT_SECS, n = cur_clusters(fs);
    for (uint32_t k = 0; k < 256; k++) {
      uint32_t c = fi * 256u + k, v = 0;
      if (c == 0) v = 0xFFF8; else if (c == 1) v = 0xFFFF; else if (c == 2 || c == 3) v = 0xFFFF;
      else if (c >= 4 && c < 4 + n) v = (c == 4 + n - 1) ? 0xFFFF : c + 1;
      w16(b + 2 * k, v);
    }
  } else if (lba < START_DATA) {
    if (lba == START_ROOT) {
      char lab[11]; memset(lab, ' ', 11); memcpy(lab, fs->label, slen(fs->label) > 11 ? 11 : slen(fs->label));
      dirent(b, lab, 0x08, 0, 0);
      dirent(b + 32, "INFO_UF2TXT", 0x01, 2, slen(fs->info_txt));
      dirent(b + 64, "INDEX   HTM", 0x01, 3, slen(fs->index_htm));
      dirent(b + 96, "CURRENT UF2", 0x01, fs->cur_bytes ? 4 : 0, uf2fs_current_size(fs));
    }
  } else {
    uint32_t cl = lba - START_DATA + 2u;
    if (cl == 2) memcpy(b, fs->info_txt, slen(fs->info_txt));
    else if (cl == 3) memcpy(b, fs->index_htm, slen(fs->index_htm));
    else if (cl >= 4 && cl < 4 + cur_clusters(fs)) {
      uint32_t i = cl - 4, addr = fs->cur_base + 256u * i;
      w32(b, UF2_MAGIC0); w32(b + 4, UF2_MAGIC1); w32(b + 8, UF2_FLAG_FAMILY); w32(b + 12, addr); w32(b + 16, 256);
      w32(b + 20, i); w32(b + 24, cur_clusters(fs)); w32(b + 28, fs->family);
      fs->read(fs->ctx, addr, b + 32, 256); w32(b + 508, UF2_MAGIC_END);
    }
  }
}
