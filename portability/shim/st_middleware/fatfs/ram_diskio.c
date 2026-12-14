/* RAM disk: one static array, 512-byte sectors. Needs no hardware, so the same file runs in the host test and on a board.
 * With FR_RAMDISK_EXTERNAL defined the application owns the array: uint8_t fr_ramdisk[FR_RAMDISK_SECTORS * 512]. */
#include <string.h>
#include "ram_diskio.h"

#ifdef FR_RAMDISK_EXTERNAL
extern uint8_t fr_ramdisk[];
#else
static uint8_t fr_ramdisk[FR_RAMDISK_SECTORS * 512u];
#endif
static volatile DSTATUS stat = STA_NOINIT;

static DSTATUS ram_init(BYTE lun) { (void)lun; stat = 0; return stat; }
static DSTATUS ram_status(BYTE lun) { (void)lun; return stat; }
static DRESULT ram_read(BYTE lun, BYTE *buf, DWORD sector, UINT count) {
  (void)lun; if (stat & STA_NOINIT) return RES_NOTRDY;
  if (!buf || count == 0 || sector >= FR_RAMDISK_SECTORS || count > FR_RAMDISK_SECTORS - sector) return RES_PARERR;   /* no sector + count: it can wrap */
  memcpy(buf, &fr_ramdisk[sector * 512u], count * 512u); return RES_OK;
}
static DRESULT ram_write(BYTE lun, const BYTE *buf, DWORD sector, UINT count) {
  (void)lun; if (stat & STA_NOINIT) return RES_NOTRDY;
  if (!buf || count == 0 || sector >= FR_RAMDISK_SECTORS || count > FR_RAMDISK_SECTORS - sector) return RES_PARERR;
  memcpy(&fr_ramdisk[sector * 512u], buf, count * 512u); return RES_OK;
}
static DRESULT ram_ioctl(BYTE lun, BYTE cmd, void *buf) {
  (void)lun; if (stat & STA_NOINIT) return RES_NOTRDY;
  if (cmd != CTRL_SYNC && !buf) return RES_PARERR;
  switch (cmd) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *(DWORD *)buf = FR_RAMDISK_SECTORS; return RES_OK;
    case GET_SECTOR_SIZE: *(WORD *)buf = 512; return RES_OK;
    case GET_BLOCK_SIZE: *(DWORD *)buf = 1; return RES_OK;
    default: return RES_PARERR;
  }
}
const Diskio_drvTypeDef RAMDISK_Driver = { ram_init, ram_status, ram_read, ram_write, ram_ioctl };
