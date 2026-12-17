/* MCUboot flash port for the MSPM33C321A main flash, written for this port (the SDK's customer secure code uses flash offsets from 0
 * and GSC protection; this runs from 0x10000000 as an ordinary image). fa_off is the memory address; the flash controller takes
 * the offset from 0x10000000. Writes are 64-bit units (MCUboot's largest alignment is 8) with hardware-generated ECC, run from RAM (driverlib's FromRAM variants). */
#include <stdint.h>
#include <string.h>
#include <sysflash/sysflash.h>
#include "flash_map_backend/flash_map_backend.h"
#include "mcuboot_config/mcuboot_config.h"
#include "ti_msp_dl_config.h"
#include "layout.h"

#define SECTOR 2048u
#define WORD 8u

extern void bl_fail(const char *why);

static struct flash_area boot_area = {.fa_id = FLASH_AREA_BOOTLOADER, .fa_device_id = FLASH_DEVICE_INTERNAL_FLASH, .fa_off = BL_BASE, .fa_size = BL_SIZE};
static struct flash_area primary   = {.fa_id = FLASH_AREA_IMAGE_0, .fa_device_id = FLASH_DEVICE_INTERNAL_FLASH, .fa_off = PRIMARY_BASE, .fa_size = SLOT_SIZE};
static struct flash_area secondary = {.fa_id = FLASH_AREA_IMAGE_1, .fa_device_id = FLASH_DEVICE_INTERNAL_FLASH, .fa_off = SECONDARY_BASE, .fa_size = SLOT_SIZE};
static struct flash_area *areas[] = {&boot_area, &primary, &secondary, NULL};

int flash_device_base(uint8_t fd_id, uintptr_t *ret) { if (fd_id != FLASH_DEVICE_INTERNAL_FLASH) return -1; *ret = FLASH_BASE; return 0; }

int flash_area_open(uint8_t id, const struct flash_area **fa)
{
    for (int i = 0; areas[i]; i++) if (areas[i]->fa_id == id) { *fa = areas[i]; return 0; }
    return -1;
}
void flash_area_close(const struct flash_area *fa) { (void) fa; }

int flash_area_read(const struct flash_area *fa, uint32_t off, void *dst, uint32_t len)
{
    if (off + len > fa->fa_size) return -1;
    memcpy(dst, (const void *) (fa->fa_off + off), len);
    return 0;
}

int flash_area_write(const struct flash_area *fa, uint32_t off, const void *src, uint32_t len)
{
    uint32_t addr = fa->fa_off + off;
    if (off + len > fa->fa_size || (addr % WORD) || (len % WORD)) return -1;
    /* the source may sit in flash (word alignment is not guaranteed): copy each 8 bytes to an aligned RAM buffer */
    uint32_t buf[2];
    DL_GSC_acquireFlashSemaphore(GSC);
    for (uint32_t i = 0; i < len; i += WORD, addr += WORD) {
        memcpy(buf, (const uint8_t *) src + i, WORD);
        if (DL_FlashCTL_programMemoryBlockingFromRAM64WithECCGenerated(FLASHCTL, addr - FLASH_BASE, buf, 2, DL_FLASHCTL_REGION_SELECT_MAIN) != DL_FLASHCTL_COMMAND_STATUS_PASSED) {
            DL_GSC_clearFlashSemaphore(GSC);
            return -1;
        }
    }
    DL_GSC_clearFlashSemaphore(GSC);
    return 0;
}

int flash_area_erase(const struct flash_area *fa, uint32_t off, uint32_t len)
{
    uint32_t addr = fa->fa_off + off;
    if (off + len > fa->fa_size || (addr % SECTOR) || (len % SECTOR)) return -1;
    DL_GSC_acquireFlashSemaphore(GSC);
    for (uint32_t a = addr; a < addr + len; a += SECTOR) {
        DL_FlashCTL_executeClearStatus(FLASHCTL);
        DL_FlashCTL_unprotectSector(FLASHCTL, a - FLASH_BASE, DL_FLASHCTL_REGION_SELECT_MAIN);
        if (DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, a - FLASH_BASE, DL_FLASHCTL_COMMAND_SIZE_SECTOR) != DL_FLASHCTL_COMMAND_STATUS_PASSED) {
            DL_GSC_clearFlashSemaphore(GSC);
            return -1;
        }
    }
    DL_GSC_clearFlashSemaphore(GSC);
    return 0;
}

size_t flash_area_align(const struct flash_area *fa) { (void) fa; return WORD; }
uint8_t flash_area_erased_val(const struct flash_area *fa) { (void) fa; return 0xFF; }

int flash_area_get_sectors(int idx, uint32_t *cnt, struct flash_sector *ret)
{
    const struct flash_area *fa;
    if (flash_area_open((uint8_t) idx, &fa)) return -1;
    uint32_t n = fa->fa_size / SECTOR;
    if (n > *cnt) return -1;
    for (uint32_t i = 0; i < n; i++) { ret[i].fs_off = i * SECTOR; ret[i].fs_size = SECTOR; }
    *cnt = n;
    return 0;
}

int flash_area_id_from_multi_image_slot(int image_index, int slot)
{
    (void) image_index;
    return slot == 0 ? FLASH_AREA_IMAGE_0 : slot == 1 ? FLASH_AREA_IMAGE_1 : FLASH_AREA_IMAGE_SCRATCH;
}
int flash_area_id_from_image_slot(int slot) { return flash_area_id_from_multi_image_slot(0, slot); }
int flash_area_id_to_multi_image_slot(int image_index, int area_id)
{
    (void) image_index;
    return area_id == FLASH_AREA_IMAGE_0 ? 0 : area_id == FLASH_AREA_IMAGE_1 ? 1 : -1;
}
int flash_area_id_to_image_slot(int area_id) { return flash_area_id_to_multi_image_slot(0, area_id); }
