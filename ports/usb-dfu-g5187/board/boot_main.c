// DFU bootloader for the LP-MSPM0G5187: TinyUSB DFU mode on the chip's own USB port.
// Boot: if a valid application is recorded and nobody asked for DFU, jump to it before any peripheral is touched.
// Otherwise run DFU: download writes the application region 1 kB at a time, manifest checks a CRC32 trailer and only
// then writes the image record; upload reads the stored file back.
#include <string.h>
#include "ti_msp_dl_config.h"
#include "bsp/board_api.h"
#include "tusb.h"
#include "layout.h"

//--------------------------------------------------------------------+
// Image check and jump
//--------------------------------------------------------------------+
static const frl_info_t *record(void) { return (const frl_info_t *) FRL_REC_ADDR; }

// A record exists, its file length fits, the trailer at the end of the file agrees with it and the payload CRC matches.
static bool app_valid(uint32_t *file_len) {
  const frl_info_t *r = record();
  if (r->magic != FRL_RECORD_MAGIC || r->len < 32 || r->len > FRL_APP_MAX || (r->len & 15u)) return false;
  const frl_info_t *t = (const frl_info_t *) (FRL_APP_BASE + r->len - sizeof(frl_info_t));
  if (t->magic != FRL_TRAILER_MAGIC || t->len != r->len - sizeof(frl_info_t) || t->crc != r->crc) return false;
  if (frl_crc32((const uint8_t *) FRL_APP_BASE, t->len) != t->crc) return false;
  const uint32_t *vt = (const uint32_t *) FRL_APP_BASE;
  if (vt[0] < FRL_RAM_BASE || vt[0] > FRL_RAM_END || vt[1] < FRL_APP_BASE || vt[1] >= FRL_APP_BASE + t->len) return false;
  if (file_len) *file_len = r->len;
  return true;
}

static void jump_to_app(void) {
  const uint32_t *vt = (const uint32_t *) FRL_APP_BASE;
  // nothing is enabled yet, so PRIMASK stays 0 and the application starts as after a reset
#ifdef FRL_JUMP_MASKED          // experiment only: the mistake of leaving interrupts masked across the jump
  __disable_irq();
#endif
  SCB->VTOR = FRL_APP_BASE;
  __set_MSP(vt[0]);
  ((void (*)(void)) vt[1])();
  while (1) {}
}

//--------------------------------------------------------------------+
// Flash (only the application region and the record sector; the bootloader never writes below FRL_APP_BASE)
//--------------------------------------------------------------------+
static bool flash_erase(uint32_t addr) {
  if (addr < FRL_APP_BASE || addr >= FRL_REC_ADDR + FRL_SECTOR) return false;
  __disable_irq();
  DL_FlashCTL_executeClearStatus(FLASHCTL);
  DL_FlashCTL_unprotectSector(FLASHCTL, addr, DL_FLASHCTL_REGION_SELECT_MAIN);
  bool ok = DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, addr, DL_FLASHCTL_COMMAND_SIZE_SECTOR) == DL_FLASHCTL_COMMAND_STATUS_PASSED;
  __enable_irq();
  return ok;
}

// len bytes from a 4-byte aligned source, written as 64-bit words with hardware ECC; a short tail is padded with 0xFF
static bool flash_write(uint32_t addr, const uint8_t *src, uint32_t len) {
  if (addr < FRL_APP_BASE || (addr & 7u) || addr + len > FRL_REC_ADDR + FRL_SECTOR) return false;
  for (uint32_t off = 0; off < len; off += 8) {
    uint32_t w[2] = {0xFFFFFFFFu, 0xFFFFFFFFu};
    memcpy(w, src + off, (len - off) < 8 ? (len - off) : 8);
    __disable_irq();
    DL_FlashCTL_executeClearStatus(FLASHCTL);
    DL_FlashCTL_unprotectSector(FLASHCTL, addr + off, DL_FLASHCTL_REGION_SELECT_MAIN);
    bool ok = DL_FlashCTL_programMemoryFromRAM64WithECCGenerated(FLASHCTL, addr + off, w) == DL_FLASHCTL_COMMAND_STATUS_PASSED;
    __enable_irq();
    if (!ok) return false;
  }
  return true;
}

//--------------------------------------------------------------------+
// DFU callbacks
//--------------------------------------------------------------------+
// 80 MHz cycles spent inside the callbacks, for a debugger to read: [0] last download block, [1] sum over the download,
// [2] last manifest (CRC32 over the image plus the record write)
volatile uint32_t gFrlT[3];
static uint32_t cyc_now(void) {
  uint32_t t1, v, t2;
  do { t1 = board_millis(); v = SysTick->VAL; t2 = board_millis(); } while (t1 != t2);
  return t1 * (SysTick->LOAD + 1u) + (SysTick->LOAD - v);
}
static uint32_t rx_total;          // bytes of the file written so far
static uint32_t next_block;        // block number the next download must carry
static uint32_t reset_at_ms;       // nonzero: reset the chip at this time (after a good manifest)

uint32_t tud_dfu_get_timeout_cb(uint8_t alt, uint8_t state) { (void) alt; (void) state; return 1; }

static void download_block(uint16_t block_num, uint8_t const *data, uint16_t length);
void tud_dfu_download_cb(uint8_t alt, uint16_t block_num, uint8_t const *data, uint16_t length) {
  (void) alt;
  uint32_t c0 = cyc_now();
  download_block(block_num, data, length);
  gFrlT[0] = cyc_now() - c0;
  gFrlT[1] = block_num == 0 ? gFrlT[0] : gFrlT[1] + gFrlT[0];
}
static void download_block(uint16_t block_num, uint8_t const *data, uint16_t length) {
  if (block_num == 0) {                     // a new download: forget the old image first
    rx_total = 0; next_block = 0;
    if (!flash_erase(FRL_REC_ADDR)) { tud_dfu_finish_flashing(DFU_STATUS_ERR_ERASE); return; }
  }
  if (block_num != next_block) { tud_dfu_finish_flashing(DFU_STATUS_ERR_ADDRESS); return; }
  uint32_t addr = FRL_APP_BASE + (uint32_t) block_num * FRL_XFER_SIZE;
  if (addr + length > FRL_REC_ADDR) { tud_dfu_finish_flashing(DFU_STATUS_ERR_ADDRESS); return; }
  if (!flash_erase(addr)) { tud_dfu_finish_flashing(DFU_STATUS_ERR_ERASE); return; }
  if (!flash_write(addr, data, length)) { tud_dfu_finish_flashing(DFU_STATUS_ERR_PROG); return; }
  rx_total += length; next_block++;
  tud_dfu_finish_flashing(DFU_STATUS_OK);
}

// Manifest: the file must end in a trailer that names its own length and CRC32, and the flash must match it.
static void manifest(void);
void tud_dfu_manifest_cb(uint8_t alt) {
  (void) alt;
  uint32_t c0 = cyc_now();
  manifest();
  gFrlT[2] = cyc_now() - c0;
}
static void manifest(void) {
  if (rx_total < 32 || (rx_total & 15u)) { tud_dfu_finish_flashing(DFU_STATUS_ERR_FILE); return; }
  const frl_info_t *t = (const frl_info_t *) (FRL_APP_BASE + rx_total - sizeof(frl_info_t));
  if (t->magic != FRL_TRAILER_MAGIC || t->len != rx_total - sizeof(frl_info_t)) { tud_dfu_finish_flashing(DFU_STATUS_ERR_FILE); return; }
  if (frl_crc32((const uint8_t *) FRL_APP_BASE, t->len) != t->crc) { tud_dfu_finish_flashing(DFU_STATUS_ERR_VERIFY); return; }
  frl_info_t rec = {FRL_RECORD_MAGIC, rx_total, t->crc, t->version};
  if (!flash_write(FRL_REC_ADDR, (const uint8_t *) &rec, sizeof(rec))) { tud_dfu_finish_flashing(DFU_STATUS_ERR_PROG); return; }
  if (!app_valid(NULL)) { tud_dfu_finish_flashing(DFU_STATUS_ERR_FIRMWARE); return; }
  reset_at_ms = board_millis() + 300; if (!reset_at_ms) reset_at_ms = 1;
  tud_dfu_finish_flashing(DFU_STATUS_OK);
}

uint16_t tud_dfu_upload_cb(uint8_t alt, uint16_t block_num, uint8_t *data, uint16_t length) {
  (void) alt;
  uint32_t flen;
  if (!app_valid(&flen)) return 0;
  uint32_t off = (uint32_t) block_num * FRL_XFER_SIZE;
  if (off >= flen) return 0;
  uint32_t n = flen - off; if (n > length) n = length;
  memcpy(data, (const void *) (FRL_APP_BASE + off), n);
  return (uint16_t) n;
}

void tud_dfu_abort_cb(uint8_t alt) { (void) alt; }

//--------------------------------------------------------------------+
int main(void) {
  uint32_t flag = FRL_BOOT_FLAG;
  FRL_BOOT_FLAG = 0;
  if (flag != FRL_BOOT_MAGIC && app_valid(NULL)) jump_to_app();

  board_init();
  tusb_rhport_init_t dev_init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO};
  tusb_init(BOARD_TUD_RHPORT, &dev_init);
  board_init_after_tusb();
  uint32_t t0 = 0; bool on = false;
  while (1) {
    tud_task();
    if (board_millis() - t0 >= 100) { t0 = board_millis(); on = !on; board_led_write(on); }  // fast blink = bootloader
    if (reset_at_ms && (int32_t) (board_millis() - reset_at_ms) >= 0) { FRL_BOOT_FLAG = 0; NVIC_SystemReset(); }
  }
}
