/* SPDX-License-Identifier: BSD-3-Clause */
/* UF2 block parser, address filter and transfer session. Portable C99: no board code, no flash driver, no USB.
 * The UF2 file format is Microsoft's (https://github.com/microsoft/uf2): 512-byte blocks, 32-byte header, up to
 * 476 bytes of payload, 4-byte end magic. This file is written from that format description. */
#ifndef FRL_UF2_H
#define FRL_UF2_H
#include <stdint.h>
#include <stddef.h>

#define UF2_BLOCK_SIZE     512u
#define UF2_MAX_PAYLOAD    476u
#define UF2_MAGIC0         0x0A324655u   /* "UF2\n" */
#define UF2_MAGIC1         0x9E5D5157u
#define UF2_MAGIC_END      0x0AB16F30u
#define UF2_FLAG_NOT_MAIN  0x00000001u   /* block is not for main flash */
#define UF2_FLAG_CONTAINER 0x00001000u   /* file container */
#define UF2_FLAG_FAMILY    0x00002000u   /* the fileSize field holds a family id */
#define UF2_MAX_BLOCKS     2048u         /* most blocks one transfer may announce */

typedef enum {
  UF2_OK = 0,
  UF2_SHORT,        /* fewer than 512 bytes handed in */
  UF2_BAD_MAGIC,    /* a magic word is wrong: not a UF2 block */
  UF2_BAD_FLAGS,    /* NOT_MAIN_FLASH or container flag set */
  UF2_BAD_FAMILY,   /* no family id, or not ours */
  UF2_BAD_SIZE,     /* payload size not a multiple of 8 in 8..476, or target address not a multiple of 8 */
  UF2_BAD_BLOCKNO,  /* numBlocks is 0 or above UF2_MAX_BLOCKS, or blockNo is not below numBlocks */
  UF2_IN_BOOTLOADER,/* address filter: the range touches the bootloader's sectors */
  UF2_IN_NONMAIN,   /* address filter: the range touches NONMAIN */
  UF2_OUT_OF_RANGE  /* address filter: anywhere else outside the application region */
} uf2_status_t;

typedef struct {
  uint32_t flags, target_addr, payload_size, block_no, num_blocks, family;
  const uint8_t *data;   /* points into the caller's 512-byte buffer */
} uf2_block_t;

/* Where a block may write. Main flash is [0, main_end); the bootloader owns [0, app_base); the application owns
 * [app_base, app_end); anything between app_end and main_end (the record sector) is refused too. */
typedef struct {
  uint32_t app_base, app_end, main_end;
  uint32_t nonmain_base, nonmain_end;
  uint32_t family;
} uf2_layout_t;

const char *uf2_status_name(uf2_status_t s);

/* Check the format only: length, magics, flags, family id, sizes, block numbers. Fills *out on UF2_OK. */
uf2_status_t uf2_parse(const uint8_t *blk, size_t len, const uf2_layout_t *lay, uf2_block_t *out);

/* Address filter, on its own so it can be tested alone: may [addr, addr+len) be written? Returns UF2_OK,
 * UF2_IN_BOOTLOADER, UF2_IN_NONMAIN or UF2_OUT_OF_RANGE. Wrap-around of addr+len is out of range. */
uf2_status_t uf2_addr_check(const uf2_layout_t *lay, uint32_t addr, uint32_t len);

/* ---- transfer session: one UF2 file coming in as blocks, in any order, each block possibly seen twice ---- */
typedef struct {
  void *ctx;
  int (*begin)(void *ctx);                                   /* first accepted block: invalidate the old application */
  int (*erase)(void *ctx, uint32_t sector_addr);             /* erase the sector at this address; 0 = ok */
  int (*program)(void *ctx, uint32_t addr, const uint8_t *data, uint32_t len); /* addr, len multiples of 8; 0 = ok */
  void (*read)(void *ctx, uint32_t addr, uint8_t *dst, uint32_t len);          /* read back for verify and duplicates */
} uf2_flash_t;

typedef enum {
  UF2_X_IGNORED = 0,  /* not a UF2 block (a FAT or directory write): nothing done */
  UF2_X_ACCEPTED,     /* programmed and verified */
  UF2_X_DUPLICATE,    /* a block seen before with the same content: nothing done */
  UF2_X_DONE,         /* accepted, and every announced block has arrived */
  UF2_X_REFUSED,      /* a UF2 block that fails the format or address rules: the transfer is aborted */
  UF2_X_FLASH_ERROR,  /* erase, program or verify failed: the transfer is aborted */
  UF2_X_ABORTED       /* a block of an aborted transfer: ignored until block 0 of a new one */
} uf2_result_t;

#define UF2_SECTOR       1024u
#define UF2_MAX_SECTORS  128u            /* sectors the session can track (128 kB) */
#define UF2_MAX_WORDS    (UF2_MAX_SECTORS * UF2_SECTOR / 8u)

typedef struct {
  const uf2_layout_t *lay;
  uf2_flash_t fl;
  int active, aborted, done;
  uint32_t num_blocks, received, hi_addr;
  uf2_status_t last_status;              /* why the last REFUSED happened */
  uint8_t blocks_seen[UF2_MAX_BLOCKS / 8u];
  uint8_t sector_erased[UF2_MAX_SECTORS / 8u];
  uint8_t word_written[UF2_MAX_WORDS / 8u];
} uf2_session_t;

void uf2_session_init(uf2_session_t *s, const uf2_layout_t *lay, const uf2_flash_t *fl);
uf2_result_t uf2_session_block(uf2_session_t *s, const uint8_t *blk, size_t len);
/* highest end address written so far (0 if none) */
static inline uint32_t uf2_session_end(const uf2_session_t *s) { return s->hi_addr; }
#endif
