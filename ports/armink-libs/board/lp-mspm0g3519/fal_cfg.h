/* FlashDB's flash abstraction layer on the LP-MSPM0G3519's main flash (512 kB, 1 kB sectors, 8-byte program words).
 * Bank 0 (0x00000 to 0x3FFFF) holds the image (well under 128 kB); the two partitions fill bank 1. */
#ifndef _FAL_CFG_H_
#define _FAL_CFG_H_
#include <stdint.h>
#include <stddef.h>
#define FAL_PRINTF(...)  hal_printf(__VA_ARGS__)
extern void hal_printf(const char *fmt, ...);
#define ARMINK_KV_ADDR  0x40000u
#define ARMINK_KV_LEN   0x20000u   /* 128 kB, 128 sectors */
#define ARMINK_TS_ADDR  0x60000u
#define ARMINK_TS_LEN   0x20000u   /* 128 kB, 128 sectors */
#define ARMINK_G3519    1
extern const struct fal_flash_dev mspm0_flash;
#define FAL_FLASH_DEV_TABLE { &mspm0_flash, }
#define FAL_PART_HAS_TABLE_CFG
#define FAL_PART_TABLE                                                                         \
{                                                                                              \
    {0x45503130, "kvdb", "mspm0_main", ARMINK_KV_ADDR, ARMINK_KV_LEN, 0},                      \
    {0x45503130, "tsdb", "mspm0_main", ARMINK_TS_ADDR, ARMINK_TS_LEN, 0},                      \
}
#endif
