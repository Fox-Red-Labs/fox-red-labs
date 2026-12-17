// Flash and RAM layout shared by the bootloader and the application (LP-MSPM0G5187: 128 kB main flash, 1 kB sectors).
//   0x00000 - 0x03FFF  bootloader (16 kB)
//   0x04000 - 0x1FBFF  application (113,664 B), vector table first
//   0x1FC00 - 0x1FFFF  image record (one sector): written by the bootloader only after the CRC32 check passes
// The last 16 bytes of RAM are not part of the linker's RAM: the application writes the "stay in DFU" word there
// before it resets, the bootloader reads and clears it.
#ifndef FRL_LAYOUT_H
#define FRL_LAYOUT_H
#include <stdint.h>

#define FRL_BOOT_SIZE      0x00004000u
#define FRL_APP_BASE       0x00004000u
#define FRL_REC_ADDR       0x0001FC00u
#define FRL_APP_MAX        (FRL_REC_ADDR - FRL_APP_BASE)
#define FRL_SECTOR         1024u
#define FRL_RAM_BASE       0x20200000u
#define FRL_RAM_END        0x20208000u

#define FRL_BOOT_FLAG_ADDR 0x20207FF0u
#define FRL_BOOT_MAGIC     0xDF0B007Du
#define FRL_BOOT_FLAG      (*(volatile uint32_t *) FRL_BOOT_FLAG_ADDR)

// 16-byte block. Trailer (last 16 bytes of the downloaded file): magic FRL_TRAILER_MAGIC, len = payload bytes
// before the trailer, crc = CRC32 (zlib) of that payload, version = informational.
// Record (at FRL_REC_ADDR): magic FRL_RECORD_MAGIC, len = whole file length incl. trailer, crc and version copied.
#define FRL_TRAILER_MAGIC  0x494C5246u   // bytes 'F' 'R' 'L' 'I'
#define FRL_RECORD_MAGIC   0x524C5246u   // bytes 'F' 'R' 'L' 'R'
typedef struct { uint32_t magic, len, crc, version; } frl_info_t;

#define FRL_USB_VID        0xCAFEu       // TinyUSB's example vendor id: a test value, not for a product
#define FRL_USB_PID_APP    0x4010u
#define FRL_USB_PID_BOOT   0x4011u
#define FRL_XFER_SIZE      1024u
uint32_t board_millis(void);

static inline uint32_t frl_crc32_update(uint32_t crc, const uint8_t *p, uint32_t n) {
  static const uint32_t t[16] = {0x00000000u,0x1DB71064u,0x3B6E20C8u,0x26D930ACu,0x76DC4190u,0x6B6B51F4u,0x4DB26158u,0x5005713Cu,
                                 0xEDB88320u,0xF00F9344u,0xD6D6A3E8u,0xCB61B38Cu,0x9B64C2B0u,0x86D3D2D4u,0xA00AE278u,0xBDBDF21Cu};
  while (n--) { crc ^= *p++; crc = (crc >> 4) ^ t[crc & 15u]; crc = (crc >> 4) ^ t[crc & 15u]; }
  return crc;
}
// CRC32 as zlib.crc32 computes it: start with 0xFFFFFFFF, feed the bytes, invert.
static inline uint32_t frl_crc32(const uint8_t *p, uint32_t n) { return ~frl_crc32_update(0xFFFFFFFFu, p, n); }
#endif
