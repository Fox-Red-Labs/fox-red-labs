/* FAL flash device for the LP-MSPM0G3519: DriverLib FLASHCTL calls on main flash. Program unit: one 8-byte word with the hardware
 * generating its ECC code, so FlashDB must run at a write granularity of 64 bits (each word is programmed once between erases).
 * Everything outside the two partitions is refused here, so a bug cannot reach the image or the NONMAIN area. */
#include <string.h>
#include <fdb_cfg.h>
#include <fal.h>
#include <ti/devices/msp/msp.h>
#include <ti/driverlib/driverlib.h>
#include "hal.h"
#include "fal_stats.h"

#define SEC FAL_SECSZ
#define LO  ARMINK_KV_ADDR
#define HI  (ARMINK_TS_ADDR + ARMINK_TS_LEN)

struct fal_stats g_fal;
volatile struct opmark g_mark __attribute__((section(".noinit")));

struct fal_inj g_inj;
volatile uint32_t g_hold __attribute__((section(".noinit")));
volatile uint32_t g_inj_stat __attribute__((section(".noinit")));
__attribute__((section(".TI.ramfunc"), noinline)) static void inj_exec(uint32_t loops)
{
    FLASHCTL->GEN.CMDEXEC = FLASHCTL_CMDEXEC_VAL_EXECUTE;
    for (volatile uint32_t i = loops; i; i--) { }
    g_inj_stat = FLASHCTL->GEN.STATCMD;
    g_hold = HOLD_MAGIC;
    SCB->AIRCR = 0x05FA0004u;
    for (;;) { }
}
static int inj_fire(uint32_t kind)
{
    if (g_inj.kind != kind) return 0;
    if (g_inj.skip) { g_inj.skip--; return 0; }
    g_inj.kind = 0;
    return 1;
}

static int in_range(long off, size_t n) { return off >= (long)LO && (uint32_t)off + n <= HI; }

static int fl_read(long off, uint8_t *buf, size_t size)
{
    memcpy(buf, (const void *)(uintptr_t)off, size);
    return (int)size;
}

static int fl_write(long off, const uint8_t *buf, size_t size)
{
    if (!in_range(off, size) || (off & 7) || (size & 7)) { g_fal.refused++; return -1; }
    uint32_t t0 = hal_us();
    g_mark.fop = 1; g_mark.addr = (uint32_t)off; g_mark.nprog++;
    for (size_t i = 0; i < size; i += 8) {
        uint32_t w[2];
        memcpy(w, buf + i, 8);
        DL_FlashCTL_executeClearStatus(FLASHCTL);
        DL_FlashCTL_unprotectSector(FLASHCTL, (uint32_t)off + i, DL_FLASHCTL_REGION_SELECT_MAIN);
        if (inj_fire(1)) {
            FLASHCTL->GEN.CMDTYPE = (uint32_t)DL_FLASHCTL_COMMAND_SIZE_ONE_WORD | DL_FLASHCTL_COMMAND_TYPE_PROGRAM;
            FLASHCTL->GEN.CMDBYTEN = DL_FLASHCTL_PROGRAM_64_WITH_ECC;
            DL_FlashCTL_setCommandAddress(FLASHCTL, (uint32_t)off + i);
            FLASHCTL->GEN.CMDDATA0 = w[0]; FLASHCTL->GEN.CMDDATA1 = w[1];
            inj_exec(g_inj.loops);
        }
        if (DL_FlashCTL_programMemoryBlockingFromRAM64WithECCGenerated(FLASHCTL, (uint32_t)off + i, w, 2, DL_FLASHCTL_REGION_SELECT_MAIN)
            != DL_FLASHCTL_COMMAND_STATUS_PASSED) { g_fal.prog_err++; g_mark.fop = 0; return -1; }
    }
    g_mark.fop = 0;
    g_fal.prog_calls++; g_fal.prog_bytes += size; g_fal.prog_us += hal_us() - t0;
    return (int)size;
}

static int fl_erase(long off, size_t size)
{
    if (!in_range(off, size) || (off % SEC) || (size % SEC)) { g_fal.refused++; return -1; }
    for (size_t a = 0; a < size; a += SEC) {
        uint32_t t0 = hal_us();
        g_mark.fop = 2; g_mark.addr = (uint32_t)off + (uint32_t)a; g_mark.nerase++;
        DL_FlashCTL_executeClearStatus(FLASHCTL);
        DL_FlashCTL_unprotectSector(FLASHCTL, (uint32_t)off + a, DL_FLASHCTL_REGION_SELECT_MAIN);
        if (inj_fire(2)) {
            FLASHCTL->GEN.CMDTYPE = (uint32_t)DL_FLASHCTL_COMMAND_SIZE_SECTOR | DL_FLASHCTL_COMMAND_TYPE_ERASE;
            DL_FlashCTL_setCommandAddress(FLASHCTL, (uint32_t)off + a);
            inj_exec(g_inj.loops);
        }
        DL_FLASHCTL_COMMAND_STATUS rc = DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, (uint32_t)off + a, DL_FLASHCTL_COMMAND_SIZE_SECTOR);
        g_mark.fop = 0;
        g_fal.erase_us += hal_us() - t0;
        if (rc != DL_FLASHCTL_COMMAND_STATUS_PASSED) { g_fal.erase_err++; return -1; }
        g_fal.erase_total++;
        g_fal.erase_cnt[((uint32_t)off + a - LO) / SEC]++;
    }
    return (int)size;
}

const struct fal_flash_dev mspm0_flash = {
    .name = "mspm0_main", .addr = 0, .len = 0x80000, .blk_size = SEC,
    .ops = { NULL, fl_read, fl_write, fl_erase }, .write_gran = FDB_WRITE_GRAN,
};
