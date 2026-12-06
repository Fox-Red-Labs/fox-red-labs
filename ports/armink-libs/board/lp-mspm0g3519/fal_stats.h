#ifndef FAL_STATS_H
#define FAL_STATS_H
#include <stdint.h>
#include <fal_cfg.h>
#define FAL_SECSZ 1024u
#define FAL_DEVNAME "mspm0_main"
#define FAL_NSEC ((ARMINK_TS_ADDR + ARMINK_TS_LEN - ARMINK_KV_ADDR) / FAL_SECSZ)
struct fal_stats {
    uint32_t erase_total, erase_us, erase_err, prog_calls, prog_bytes, prog_us, prog_err, refused;
    uint16_t erase_cnt[FAL_NSEC];     /* erases per 1 kB sector since this boot, from ARMINK_KV_ADDR */
};
extern struct fal_stats g_fal;
/* What the program was doing when the chip was reset. Lives in a section the start-up code does not clear; valid when magic matches.
 * opn: loop pass; key: 0 none, 1 to 32 record r00..r31, 33 ctr; fop: 0 outside flash calls, 1 program, 2 erase; addr: flash address of that call. */
struct opmark { uint32_t magic, opn, key, fop, addr, nprog, nerase; };
#define OPMARK_MAGIC 0x4F504D4Bu
extern volatile struct opmark g_mark;
/* Cut injection for the hunt: when armed (kind 1 program, 2 erase), the flash layer lets `skip` such calls through, then starts the next one, waits `loops` turns of a
 * RAM-resident loop (about 50 ns each) while the flash controller works, records the controller's status, sets g_hold and requests a system reset. After the reset the
 * program stops at the top of main (before the database is opened) while g_hold is set, so the host can read the marker and the partition as the reset left them. */
struct fal_inj { volatile uint32_t kind, skip, loops; };
extern struct fal_inj g_inj;
extern volatile uint32_t g_hold, g_inj_stat;
#define HOLD_MAGIC 0x484F4C44u
#endif
