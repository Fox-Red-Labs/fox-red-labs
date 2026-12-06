/* FAL flash device for the CC2340R5: TI's driverlib flash calls (ROM erase and program) on the main flash.
 * Everything outside the two partitions is refused here, so a bug cannot reach the image, the Zigbee storage at
 * 0x7D000 or the CCFG. Erase counts are kept per sector for the report. */
#include <string.h>
#include <fdb_cfg.h>
#include <fal.h>
#include <ti/devices/DeviceFamily.h>
#include DeviceFamily_constructPath(driverlib/flash.h)
#include DeviceFamily_constructPath(cmsis/device.h)
#include "hal.h"
#include "fal_stats.h"

#define SEC 2048u
#define LO  ARMINK_KV_ADDR
#define HI  (ARMINK_TS_ADDR + ARMINK_TS_LEN)

struct fal_stats g_fal;

static int in_range(long off, size_t n)
{
    return off >= (long)LO && (uint32_t)off + n <= HI;
}

static int fl_read(long off, uint8_t *buf, size_t size)
{
    memcpy(buf, (const void *)(uintptr_t)off, size);
    return (int)size;
}

static int fl_write(long off, const uint8_t *buf, size_t size)
{
    uint8_t tmp[32];
    size_t done = 0;
    if (!in_range(off, size)) { g_fal.refused++; return -1; }
    uint32_t t0 = hal_us();
    while (done < size) {
        size_t n = size - done > sizeof tmp ? sizeof tmp : size - done;
        memcpy(tmp, buf + done, n);                       /* the ROM call cannot read its source from flash */
        uint32_t pm = __get_PRIMASK(); __disable_irq();
        uint32_t rc = FlashProgram(tmp, (uint32_t)off + (uint32_t)done, (uint32_t)n);
        if (!pm) __enable_irq();
        if (rc != 0) { g_fal.prog_err++; return -1; }
        done += n;
    }
    g_fal.prog_calls++; g_fal.prog_bytes += size; g_fal.prog_us += hal_us() - t0;
    return (int)size;
}

static int fl_erase(long off, size_t size)
{
    if (!in_range(off, size) || (off % SEC) || (size % SEC)) { g_fal.refused++; return -1; }
    for (size_t a = 0; a < size; a += SEC) {
        uint32_t t0 = hal_us();
        uint32_t pm = __get_PRIMASK(); __disable_irq();
        uint32_t rc = FlashEraseSector((uint32_t)off + (uint32_t)a);
        if (!pm) __enable_irq();
        g_fal.erase_us += hal_us() - t0;
        if (rc != 0) { g_fal.erase_err++; return -1; }
        g_fal.erase_total++;
        g_fal.erase_cnt[((uint32_t)off + a - LO) / SEC]++;
    }
    return (int)size;
}

const struct fal_flash_dev cc23_flash = {
    .name = "cc23_main", .addr = 0, .len = 0x80000, .blk_size = SEC,
    .ops = { NULL, fl_read, fl_write, fl_erase }, .write_gran = FDB_WRITE_GRAN,
};
