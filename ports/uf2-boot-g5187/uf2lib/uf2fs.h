/* SPDX-License-Identifier: BSD-3-Clause */
/* The virtual FAT16 volume a UF2 bootloader shows: INFO_UF2.TXT, INDEX.HTM and CURRENT.UF2. Read side only.
 * Layout (the layout every UF2 bootloader uses): sector 0 boot sector, 32 sectors per FAT, two FATs, 4 root directory
 * sectors, then one-sector clusters from cluster 2: INFO_UF2.TXT, INDEX.HTM, CURRENT.UF2. Portable C99. */
#ifndef FRL_UF2FS_H
#define FRL_UF2FS_H
#include <stdint.h>

#define UF2FS_SECTORS 8000u            /* 4 MB volume, 7,931 clusters: FAT16 */

typedef struct {
  const char *label;                   /* up to 11 characters, upper case */
  const char *info_txt;                /* each text file must fit one 512-byte sector */
  const char *index_htm;
  uint32_t family;
  uint32_t cur_base;                   /* CURRENT.UF2 serves [cur_base, cur_base + cur_bytes) in 256-byte blocks */
  uint32_t cur_bytes;                  /* multiple of 256; 0 = an empty file */
  void *ctx;
  void (*read)(void *ctx, uint32_t addr, uint8_t *dst, uint32_t len);
} uf2fs_t;

uint32_t uf2fs_current_size(const uf2fs_t *fs);              /* bytes of CURRENT.UF2 (2 * cur_bytes) */
void uf2fs_read_sector(const uf2fs_t *fs, uint32_t lba, uint8_t *buf);   /* 512 bytes; sectors past the volume are not asked for */
#endif
