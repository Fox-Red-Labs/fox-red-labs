/* Host replay of the LP-MSPM0G3519 key-value partition: same partition address and length, 1 kB sectors, 8-byte program words. */
#ifndef _FAL_CFG_H_
#define _FAL_CFG_H_
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#define FAL_PRINTF(...)  printf(__VA_ARGS__)
extern const struct fal_flash_dev host_flash;
#define FAL_FLASH_DEV_TABLE { &host_flash, }
#define FAL_PART_HAS_TABLE_CFG
#define FAL_PART_TABLE { {0x45503130, "kvdb", "mspm0_main", 0x40000u, 0x20000u, 0}, }
#endif
