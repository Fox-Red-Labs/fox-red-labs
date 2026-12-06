/* FlashDB's flash abstraction layer on the CC2340R5's main flash (512 kB, 2 kB sectors).
 * Two partitions in the free middle of the flash: the image uses the bottom (this build is well under 0x40000),
 * and the top 12 kB (0x7D000 to 0x7FFFF) and the CCFG sector are left alone. */
#ifndef _FAL_CFG_H_
#define _FAL_CFG_H_
#include <stdint.h>
#include <stddef.h>

#define FAL_PRINTF(...)  hal_printf(__VA_ARGS__)
extern void hal_printf(const char *fmt, ...);

#define ARMINK_KV_ADDR  0x50000u
#define ARMINK_KV_LEN   0x10000u   /* 64 kB, 32 sectors */
#define ARMINK_TS_ADDR  0x60000u
#define ARMINK_TS_LEN   0x18000u   /* 96 kB, 48 sectors */

extern const struct fal_flash_dev cc23_flash;
#define FAL_FLASH_DEV_TABLE { &cc23_flash, }

#define FAL_PART_HAS_TABLE_CFG
#define FAL_PART_TABLE                                                                         \
{                                                                                              \
    {0x45503130, "kvdb", "cc23_main", ARMINK_KV_ADDR, ARMINK_KV_LEN, 0},                       \
    {0x45503130, "tsdb", "cc23_main", ARMINK_TS_ADDR, ARMINK_TS_LEN, 0},                       \
}
#endif
