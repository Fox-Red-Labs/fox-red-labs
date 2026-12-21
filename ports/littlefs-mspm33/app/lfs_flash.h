#ifndef LFS_FLASH_H
#define LFS_FLASH_H
#include "lfs.h"
#define LFS_FLASH_BASE   0x100F0000u   // top 64 kB of the 1 MB main flash
#define LFS_FLASH_BLOCK  2048u         // one flash sector
#define LFS_FLASH_BLOCKS 32u
#define LFS_CACHE        256u
extern volatile uint32_t lfs_in_op;
extern uint32_t lfs_flash_us, lfs_erases, lfs_progs;
extern const struct lfs_config lfs_cfg;
extern uint8_t lfs_file_buf[LFS_CACHE];
#endif
