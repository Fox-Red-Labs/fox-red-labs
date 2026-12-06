#ifndef FAL_STATS_H
#define FAL_STATS_H
#include <stdint.h>
#include <fal_cfg.h>
#define FAL_SECSZ 2048u
#define FAL_DEVNAME "cc23_main"
#define FAL_NSEC ((ARMINK_TS_ADDR + ARMINK_TS_LEN - ARMINK_KV_ADDR) / 2048u)
struct fal_stats {
    uint32_t erase_total, erase_us, erase_err, prog_calls, prog_bytes, prog_us, prog_err, refused;
    uint16_t erase_cnt[FAL_NSEC];     /* erases per 2 kB sector since this boot, from 0x50000 */
};
extern struct fal_stats g_fal;
#endif
