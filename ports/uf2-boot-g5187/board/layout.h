/* SPDX-License-Identifier: BSD-3-Clause */
// Flash and RAM layout shared by the UF2 bootloader and the application (LP-MSPM0G5187: 128 kB main flash, 1 kB sectors).
//   0x00000 - 0x03FFF  bootloader (16 kB)
//   0x04000 - 0x1FBFF  application (113,664 B), vector table first
//   0x1FC00 - 0x1FFFF  record (one sector): written by the bootloader after the last block of a file has arrived
// The last 16 bytes of RAM are not part of the linker's RAM: the application writes the "stay in the bootloader" word there
// before it resets, the bootloader reads and clears it.
#ifndef FRL_LAYOUT_H
#define FRL_LAYOUT_H
#include <stdint.h>

#define FRL_BOOT_SIZE      0x00004000u
#define FRL_APP_BASE       0x00004000u
#define FRL_REC_ADDR       0x0001FC00u
#define FRL_APP_END        FRL_REC_ADDR
#define FRL_MAIN_END       0x00020000u
#define FRL_NONMAIN_BASE   0x41C00000u
#define FRL_NONMAIN_END    0x41C00200u      /* BCR and BSL configuration: 512 bytes */
#define FRL_SECTOR         1024u
#define FRL_RAM_BASE       0x20200000u
#define FRL_RAM_END        0x20208000u
#define FRL_UF2_FAMILY     0xA691D60Du      /* provisional: chosen at random, not registered with the UF2 family list */

#define FRL_BOOT_FLAG_ADDR 0x20207FF0u
#define FRL_BOOT_MAGIC     0x42F20B01u
#define FRL_BOOT_FLAG      (*(volatile uint32_t *) FRL_BOOT_FLAG_ADDR)

// Record at FRL_REC_ADDR: magic, len = application bytes counted from FRL_APP_BASE (multiple of 16), crc = CRC32 (zlib) of them, family,
// then transfer statistics for a debugger: blocks accepted, ms from the first to the last block, 80 MHz cycles spent in the session code.
#define FRL_RECORD_MAGIC   0x52463255u      /* bytes 'U' '2' 'F' 'R' */
typedef struct { uint32_t magic, len, crc, family, blocks, ms, cycles, reserved; } frl_rec_t;

#define FRL_USB_VID        0xCAFEu          // TinyUSB's example vendor id: a test value, not for a product
#define FRL_USB_PID        0x4020u
uint32_t board_millis(void);

static inline uint32_t frl_crc32_update(uint32_t crc, const uint8_t *p, uint32_t n) {
  static const uint32_t t[16] = {0x00000000u,0x1DB71064u,0x3B6E20C8u,0x26D930ACu,0x76DC4190u,0x6B6B51F4u,0x4DB26158u,0x5005713Cu,
                                 0xEDB88320u,0xF00F9344u,0xD6D6A3E8u,0xCB61B38Cu,0x9B64C2B0u,0x86D3D2D4u,0xA00AE278u,0xBDBDF21Cu};
  while (n--) { crc ^= *p++; crc = (crc >> 4) ^ t[crc & 15u]; crc = (crc >> 4) ^ t[crc & 15u]; }
  return crc;
}
static inline uint32_t frl_crc32(const uint8_t *p, uint32_t n) { return ~frl_crc32_update(0xFFFFFFFFu, p, n); }
#endif
