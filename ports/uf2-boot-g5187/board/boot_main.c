/* SPDX-License-Identifier: BSD-3-Clause */
// UF2 bootloader for the LP-MSPM0G5187: a USB mass-storage drive that takes UF2 files (TinyUSB MSC class on the chip's own USB port).
// Boot: if a valid application is recorded and the application did not ask for the drive, jump to it before any peripheral is
// touched. Otherwise show the drive. Every 512-byte sector the host writes is offered to the UF2 session (uf2lib/uf2.c): UF2 blocks
// for the application region are programmed and verified, everything else (FAT and directory writes) is ignored. When the last
// block of a file has arrived the bootloader writes the record (length, CRC32) and resets 300 ms later into the new application.
#include <string.h>
#include "ti_msp_dl_config.h"
#include "bsp/board_api.h"
#include "tusb.h"
#include "layout.h"
#include "uf2.h"
#include "uf2fs.h"

#ifndef FRL_RESET_DELAY_MS
#define FRL_RESET_DELAY_MS 300      // quiet time between the last block and the reset into the new application
#endif

//--------------------------------------------------------------------+
// Application check and jump
//--------------------------------------------------------------------+
static const frl_rec_t *record(void) { return (const frl_rec_t *) FRL_REC_ADDR; }

// A record exists, its length fits, the CRC32 of the stored bytes matches, and the vector table points into RAM and the application.
static bool app_valid(uint32_t *len) {
  const frl_rec_t *r = record();
  if (r->magic != FRL_RECORD_MAGIC || r->family != FRL_UF2_FAMILY || r->len < 16 || r->len > FRL_APP_END - FRL_APP_BASE || (r->len & 15u)) return false;
  if (frl_crc32((const uint8_t *) FRL_APP_BASE, r->len) != r->crc) return false;
  const uint32_t *vt = (const uint32_t *) FRL_APP_BASE;
  if (vt[0] < FRL_RAM_BASE || vt[0] > FRL_RAM_END || vt[1] < FRL_APP_BASE || vt[1] >= FRL_APP_BASE + r->len) return false;
  if (len) *len = r->len;
  return true;
}

static void jump_to_app(void) {
  const uint32_t *vt = (const uint32_t *) FRL_APP_BASE;
  SCB->VTOR = FRL_APP_BASE;           // nothing is enabled yet: PRIMASK stays 0 across the jump
  __set_MSP(vt[0]);
  ((void (*)(void)) vt[1])();
  while (1) {}
}

//--------------------------------------------------------------------+
// Flash: the application region and the record sector only (checked again here, below the session's own filter)
//--------------------------------------------------------------------+
// DL_FlashCTL_programMemoryFromRAM64WithECCGenerated can return before the next command has started: wait until the controller
// reports no command in progress around each command (ports/chibios-mspm0 found that two back-to-back commands lose every second word).
static void settle(void) {
  for (volatile int i = 0; i < 200; i++) {}
  while (FLASHCTL->GEN.STATCMD & FLASHCTL_STATCMD_CMDINPROGRESS_MASK) {}
  for (volatile int i = 0; i < 200; i++) {}
}
static bool in_flash_window(uint32_t a, uint32_t n) { return a >= FRL_APP_BASE && a + n <= FRL_REC_ADDR + FRL_SECTOR && a + n >= a; }

static int fl_erase(void *ctx, uint32_t addr) {
  (void) ctx;
  if ((addr & (FRL_SECTOR - 1u)) || !in_flash_window(addr, FRL_SECTOR)) return 1;
  __disable_irq();
  DL_FlashCTL_executeClearStatus(FLASHCTL);
  DL_FlashCTL_unprotectSector(FLASHCTL, addr, DL_FLASHCTL_REGION_SELECT_MAIN);
  bool ok = DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, addr, DL_FLASHCTL_COMMAND_SIZE_SECTOR) == DL_FLASHCTL_COMMAND_STATUS_PASSED;
  settle();
  __enable_irq();
  return ok ? 0 : 1;
}

static int fl_program(void *ctx, uint32_t addr, const uint8_t *src, uint32_t len) {
  (void) ctx;
  if ((addr & 7u) || (len & 7u) || !in_flash_window(addr, len)) return 1;
  for (uint32_t off = 0; off < len; off += 8) {
    uint32_t w[2]; memcpy(w, src + off, 8);
    __disable_irq();
    DL_FlashCTL_executeClearStatus(FLASHCTL);
    DL_FlashCTL_unprotectSector(FLASHCTL, addr + off, DL_FLASHCTL_REGION_SELECT_MAIN);
    bool ok = DL_FlashCTL_programMemoryFromRAM64WithECCGenerated(FLASHCTL, addr + off, w) == DL_FLASHCTL_COMMAND_STATUS_PASSED;
    settle();
    __enable_irq();
    if (!ok) return 1;
  }
  return 0;
}

static void fl_read(void *ctx, uint32_t addr, uint8_t *dst, uint32_t len) { (void) ctx; memcpy(dst, (const void *) addr, len); }
static int fl_begin(void *ctx) { return fl_erase(ctx, FRL_REC_ADDR); }   // the old application is invalid from the first accepted block on

//--------------------------------------------------------------------+
// UF2 session and the virtual volume
//--------------------------------------------------------------------+
static const uf2_layout_t layout = {FRL_APP_BASE, FRL_APP_END, FRL_MAIN_END, FRL_NONMAIN_BASE, FRL_NONMAIN_END, FRL_UF2_FAMILY};
static const uf2_flash_t flash_ops = {0, fl_begin, fl_erase, fl_program, fl_read};
static uf2_session_t session;
static uint32_t reset_at_ms;
// debugger-readable counters: [0] blocks accepted, [1] blocks refused, [2] flash errors, [3] transfers completed,
// [4] last refusal (uf2_status_t), [5] CPU cycles inside the session for the whole transfer (80 MHz), [6] first block ms, [7] last block ms
volatile uint32_t gFrlU[8];

static const char info_txt[] =
  "UF2 Bootloader v0.1 (Fox Red Labs)\r\n"
  "Model: LP-MSPM0G5187\r\n"
  "Board-ID: MSPM0G5187-LP-FRL-1\r\n"
  "Family-ID: 0xA691D60D (provisional, not registered)\r\n"
  "Application: 0x00004000 to 0x0001FBFF\r\n";
static const char index_htm[] =
  "<!doctype html><html><head><title>MSPM0G5187 UF2 bootloader</title></head><body>"
  "<p>Copy a .uf2 file for family 0xA691D60D onto this drive. The board restarts into it when the copy is complete.</p></body></html>\r\n";

static uf2fs_t vol = {"G5187BOOT", info_txt, index_htm, FRL_UF2_FAMILY, FRL_APP_BASE, 0, 0, fl_read};

static void refresh_current(void) {
  uint32_t len = 0;
  vol.cur_bytes = app_valid(&len) ? ((len + 255u) & ~255u) : 0;
}

static void finish_transfer(void) {
  uint32_t end = uf2_session_end(&session), len = (end - FRL_APP_BASE + 15u) & ~15u;
  frl_rec_t rec = {FRL_RECORD_MAGIC, len, frl_crc32((const uint8_t *) FRL_APP_BASE, len), FRL_UF2_FAMILY, gFrlU[0], gFrlU[7] - gFrlU[6], gFrlU[5], 0};
  if (fl_program(0, FRL_REC_ADDR, (const uint8_t *) &rec, sizeof rec) || !app_valid(NULL)) { gFrlU[2]++; return; }
  gFrlU[3]++;
  reset_at_ms = board_millis() + FRL_RESET_DELAY_MS; if (!reset_at_ms) reset_at_ms = 1;
}

//--------------------------------------------------------------------+
// MSC callbacks
//--------------------------------------------------------------------+
uint32_t tud_msc_inquiry2_cb(uint8_t lun, scsi_inquiry_resp_t *r, uint32_t bufsize) {
  (void) lun; (void) bufsize;
  memcpy(r->vendor_id, "FoxRed  ", 8); memcpy(r->product_id, "UF2 Bootloader  ", 16); memcpy(r->product_rev, "0.1 ", 4);
  return sizeof(scsi_inquiry_resp_t);
}
bool tud_msc_test_unit_ready_cb(uint8_t lun) { (void) lun; return true; }
void tud_msc_capacity_cb(uint8_t lun, uint32_t *block_count, uint16_t *block_size) { (void) lun; *block_count = UF2FS_SECTORS; *block_size = 512; }
bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power_condition, bool start, bool load_eject) { (void) lun; (void) power_condition; (void) start; (void) load_eject; return true; }
bool tud_msc_is_writable_cb(uint8_t lun) { (void) lun; return true; }

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset, void *buffer, uint32_t bufsize) {
  (void) lun;
  if (lba >= UF2FS_SECTORS || offset + bufsize > 512) return -1;
  uint8_t sec[512];
  uf2fs_read_sector(&vol, lba, sec);
  memcpy(buffer, sec + offset, bufsize);
  return (int32_t) bufsize;
}

static uint32_t cyc_now(void);
int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset, uint8_t *buffer, uint32_t bufsize) {
  (void) lun;
  if (lba >= UF2FS_SECTORS) return -1;
  if (offset != 0 || bufsize != 512) return (int32_t) bufsize;        // a UF2 block is one whole sector; partial pieces are not blocks
  uint32_t c0 = cyc_now();
  uf2_result_t r = uf2_session_block(&session, buffer, bufsize);
  uint32_t dc = cyc_now() - c0;
  switch (r) {
    case UF2_X_ACCEPTED: case UF2_X_DONE:
      if (!gFrlU[0]) gFrlU[6] = board_millis();
      gFrlU[0]++; gFrlU[5] += dc; gFrlU[7] = board_millis();
      if (r == UF2_X_DONE) finish_transfer();
      break;
    case UF2_X_REFUSED: gFrlU[1]++; gFrlU[4] = session.last_status; break;
    case UF2_X_FLASH_ERROR: gFrlU[2]++; break;
    default: break;
  }
  return (int32_t) bufsize;
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const scsi_cmd[16], void *buffer, uint16_t bufsize) {
  (void) scsi_cmd; (void) buffer; (void) bufsize;
  (void) tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);
  return -1;
}

static uint32_t cyc_now(void) {
  uint32_t t1, v, t2;
  do { t1 = board_millis(); v = SysTick->VAL; t2 = board_millis(); } while (t1 != t2);
  return t1 * (SysTick->LOAD + 1u) + (SysTick->LOAD - v);
}

//--------------------------------------------------------------------+
int main(void) {
  uint32_t flag = FRL_BOOT_FLAG;
  FRL_BOOT_FLAG = 0;
  if (flag != FRL_BOOT_MAGIC && app_valid(NULL)) jump_to_app();

  uf2_session_init(&session, &layout, &flash_ops);
  refresh_current();                    // CURRENT.UF2 follows the stored application (checked once, at start)
  board_init();
  tusb_rhport_init_t dev_init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO};
  tusb_init(BOARD_TUD_RHPORT, &dev_init);
  board_init_after_tusb();
  uint32_t t0 = 0; bool on = false;
  while (1) {
    tud_task();
    if (board_millis() - t0 >= 100) { t0 = board_millis(); on = !on; board_led_write(on); }  // fast blink = bootloader
    if (reset_at_ms && (int32_t) (board_millis() - reset_at_ms) >= 0) { FRL_BOOT_FLAG = 0; DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_BOOT); }   // boot reset, not SYSRST: the application then starts with the clock tree in its reset state (logs/exp-uart-garbled-after-sysrst.txt)
  }
}
