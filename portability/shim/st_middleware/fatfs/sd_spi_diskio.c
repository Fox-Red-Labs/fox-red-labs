/* SD card over SPI for FatFs. Standard SPI-mode start-up: 80 clocks, CMD0, CMD8, ACMD41, CMD58. Cards that answer CMD8 are SDv2 (block
 * addressed if CCS is set); the others are SDv1 (CMD16 sets 512 bytes). Reads and writes go one 512-byte block at a time (CMD17, CMD24).
 * All timing is HAL_GetTick, so the tick must run. Written for the HAL names only; no DriverLib call. */
#include <string.h>
#include "stm32_hal_mspm0.h"
#include "sd_spi_diskio.h"

FrSdSpiConfig fr_sd_spi;
static volatile DSTATUS stat = STA_NOINIT;
static uint8_t card_type;           /* bit 0 SDv1, bit 1 SDv2, bit 2 block addressing */
static const uint8_t ff_block[64] = { [0 ... 63] = 0xFF };

/* Any HAL_SPI_* call that does not return HAL_OK sets io_fail. xchg still returns a byte, but every wait, token read and block transfer below checks the flag first,
 * so a failed transfer is never read as "card ready" (0xFF) or as a good data token, and the caller gets STA_NOINIT or RES_ERROR. */
static volatile int io_fail;
static void cs(int level) { HAL_GPIO_WritePin(fr_sd_spi.cs_port, fr_sd_spi.cs_pin, level ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static uint8_t xchg(uint8_t b) { uint8_t r = 0xFF; if (HAL_SPI_TransmitReceive(fr_sd_spi.hspi, &b, &r, 1, 100) != HAL_OK) { io_fail = 1; return 0xFF; } return r; }
static int rx(uint8_t *buf, UINT n) { while (n) { UINT k = n > sizeof ff_block ? sizeof ff_block : n; if (HAL_SPI_TransmitReceive(fr_sd_spi.hspi, (uint8_t *)ff_block, buf, (uint16_t)k, 100) != HAL_OK) { io_fail = 1; return 0; } buf += k; n -= k; } return 1; }
static int tx(const uint8_t *buf, UINT n) { if (HAL_SPI_Transmit(fr_sd_spi.hspi, (uint8_t *)buf, (uint16_t)n, 200) != HAL_OK) { io_fail = 1; return 0; } return 1; }
static int wait_ready(uint32_t ms) { uint32_t t0 = HAL_GetTick(); do { uint8_t r = xchg(0xFF); if (io_fail) return 0; if (r == 0xFF) return 1; } while (HAL_GetTick() - t0 < ms); return 0; }
static void deselect(void) { cs(1); xchg(0xFF); }
static int select_card(void) { cs(0); xchg(0xFF); if (wait_ready(500)) return 1; deselect(); return 0; }

static uint8_t cmd(uint8_t c, uint32_t arg) {
  uint8_t crc = 0x01, r;
  if (c & 0x80) { c &= 0x7F; r = cmd(55, 0); if (r > 1) return r; }   /* ACMDn is CMD55 first */
  if (c != 12) { deselect(); if (!select_card()) return 0xFF; }
  uint8_t p[6] = { (uint8_t)(0x40 | c), (uint8_t)(arg >> 24), (uint8_t)(arg >> 16), (uint8_t)(arg >> 8), (uint8_t)arg, crc };
  if (c == 0) p[5] = 0x95; if (c == 8) p[5] = 0x87;
  if (!tx(p, 6)) return 0xFF;
  if (c == 12) xchg(0xFF);
  for (int i = 0; i < 10; i++) { r = xchg(0xFF); if (io_fail) return 0xFF; if (!(r & 0x80)) break; }
  return r;
}
static int read_block(uint8_t *buf, UINT n) {
  uint8_t t; uint32_t t0 = HAL_GetTick();
  do { t = xchg(0xFF); } while (t == 0xFF && !io_fail && HAL_GetTick() - t0 < 200);
  if (io_fail || t != 0xFE) return 0;
  if (!rx(buf, n)) return 0;
  xchg(0xFF); xchg(0xFF); return !io_fail;
}
static int write_block(const uint8_t *buf, uint8_t token) {
  if (!wait_ready(500)) return 0;
  xchg(token);
  if (token != 0xFD) { if (!tx(buf, 512)) return 0; xchg(0xFF); xchg(0xFF); if ((xchg(0xFF) & 0x1F) != 0x05) return 0; }
  return !io_fail;
}

static DSTATUS sd_init(BYTE lun) {
  (void)lun; uint8_t n, ty = 0, ocr[4];
  if (!fr_sd_spi.hspi) return STA_NOINIT;
  uint32_t fast = fr_sd_spi.fast_prescaler ? fr_sd_spi.fast_prescaler : fr_sd_spi.hspi->Init.BaudRatePrescaler;
  io_fail = 0;
  fr_sd_spi.hspi->Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_256;   /* the card starts below 400 kHz */
  if (HAL_SPI_Init(fr_sd_spi.hspi) != HAL_OK) { stat = STA_NOINIT; return stat; }
  cs(1); for (n = 0; n < 10; n++) xchg(0xFF);
  if (cmd(0, 0) == 1) {
    uint32_t t0 = HAL_GetTick();
    if (cmd(8, 0x1AA) == 1) {
      for (n = 0; n < 4; n++) ocr[n] = xchg(0xFF);
      if (ocr[2] == 0x01 && ocr[3] == 0xAA) {
        while (HAL_GetTick() - t0 < 1000 && cmd(0x80 | 41, 1UL << 30)) { }
        if (HAL_GetTick() - t0 < 1000 && cmd(58, 0) == 0) { for (n = 0; n < 4; n++) ocr[n] = xchg(0xFF); ty = (ocr[0] & 0x40) ? 6 : 2; }
      }
    } else {
      while (HAL_GetTick() - t0 < 1000 && cmd(0x80 | 41, 0)) { }
      if (HAL_GetTick() - t0 < 1000 && cmd(16, 512) == 0) ty = 1;
    }
  }
  card_type = ty; deselect();
  if (ty && !io_fail) {
    fr_sd_spi.hspi->Init.BaudRatePrescaler = fast;
    if (HAL_SPI_Init(fr_sd_spi.hspi) == HAL_OK) stat &= ~STA_NOINIT; else stat = STA_NOINIT;
  } else stat = STA_NOINIT;
  return stat;
}
static DSTATUS sd_status(BYTE lun) { (void)lun; return stat; }
static DRESULT sd_read(BYTE lun, BYTE *buf, DWORD sector, UINT count) {
  (void)lun; if (stat & STA_NOINIT) return RES_NOTRDY; if (!buf || count == 0) return RES_PARERR; io_fail = 0; if (!(card_type & 4)) sector *= 512;
  while (count) { if (cmd(17, sector) != 0 || !read_block(buf, 512)) break; buf += 512; sector += (card_type & 4) ? 1 : 512; count--; }
  deselect(); return (count || io_fail) ? RES_ERROR : RES_OK;
}
static DRESULT sd_write(BYTE lun, const BYTE *buf, DWORD sector, UINT count) {
  (void)lun; if (stat & STA_NOINIT) return RES_NOTRDY; if (!buf || count == 0) return RES_PARERR; io_fail = 0; if (!(card_type & 4)) sector *= 512;
  while (count) { if (cmd(24, sector) != 0 || !write_block(buf, 0xFE)) break; buf += 512; sector += (card_type & 4) ? 1 : 512; count--; }
  deselect(); return (count || io_fail) ? RES_ERROR : RES_OK;
}
static DRESULT sd_ioctl(BYTE lun, BYTE c, void *buf) {
  (void)lun; DRESULT res = RES_ERROR; uint8_t csd[16], st[64];
  if (stat & STA_NOINIT) return RES_NOTRDY;
  if (c != CTRL_SYNC && !buf) return RES_PARERR;
  io_fail = 0;
  switch (c) {
    case CTRL_SYNC: if (select_card()) { res = io_fail ? RES_ERROR : RES_OK; deselect(); } break;
    case GET_SECTOR_COUNT:
      if (cmd(9, 0) == 0 && read_block(csd, 16)) {
        if ((csd[0] >> 6) == 1) *(DWORD *)buf = ((((DWORD)(csd[7] & 0x3F) << 16) | ((DWORD)csd[8] << 8) | csd[9]) + 1) << 10;
        else { uint8_t nn = (csd[5] & 15) + ((csd[10] & 128) >> 7) + ((csd[9] & 3) << 1) + 2; *(DWORD *)buf = ((((DWORD)(csd[8] >> 6) | ((DWORD)csd[7] << 2) | ((DWORD)(csd[6] & 3) << 10)) + 1) << (nn - 9)); }
        res = RES_OK;
      }
      deselect(); break;
    case GET_SECTOR_SIZE: *(WORD *)buf = 512; res = RES_OK; break;
    case GET_BLOCK_SIZE:   /* the card's erase block in sectors, read from the card (as ChaN's reference driver does), not a fixed number */
      if (card_type & 2) {   /* SDv2: AU_SIZE in the 64-byte SD status (ACMD13) */
        if (cmd(0x80 | 13, 0) == 0 && read_block(st, sizeof st)) { *(DWORD *)buf = 16UL << (st[10] >> 4); res = RES_OK; }
      } else if (cmd(9, 0) == 0 && read_block(csd, 16)) {   /* SDv1: from the CSD */
        *(DWORD *)buf = (((csd[10] & 63) << 1) + ((WORD)(csd[11] & 128) >> 7) + 1) << ((csd[13] >> 6) - 1); res = RES_OK;
      }
      deselect(); break;
    default: res = RES_PARERR;
  }
  return io_fail ? RES_ERROR : res;
}
const Diskio_drvTypeDef SD_SPI_Driver = { sd_init, sd_status, sd_read, sd_write, sd_ioctl };
