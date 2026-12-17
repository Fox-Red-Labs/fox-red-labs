/* SPDX-License-Identifier: BSD-3-Clause */
#include <string.h>
#include "uf2.h"

static uint32_t le32(const uint8_t *p) { return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24); }

const char *uf2_status_name(uf2_status_t s) {
  switch (s) {
    case UF2_OK: return "ok";
    case UF2_SHORT: return "short";
    case UF2_BAD_MAGIC: return "bad-magic";
    case UF2_BAD_FLAGS: return "bad-flags";
    case UF2_BAD_FAMILY: return "bad-family";
    case UF2_BAD_SIZE: return "bad-size";
    case UF2_BAD_BLOCKNO: return "bad-blockno";
    case UF2_IN_BOOTLOADER: return "in-bootloader";
    case UF2_IN_NONMAIN: return "in-nonmain";
    case UF2_OUT_OF_RANGE: return "out-of-range";
  }
  return "?";
}

uf2_status_t uf2_parse(const uint8_t *b, size_t len, const uf2_layout_t *lay, uf2_block_t *out) {
  if (len < UF2_BLOCK_SIZE) return UF2_SHORT;
  if (le32(b) != UF2_MAGIC0 || le32(b + 4) != UF2_MAGIC1 || le32(b + 508) != UF2_MAGIC_END) return UF2_BAD_MAGIC;
  uint32_t flags = le32(b + 8);
  if (flags & (UF2_FLAG_NOT_MAIN | UF2_FLAG_CONTAINER)) return UF2_BAD_FLAGS;
  if (!(flags & UF2_FLAG_FAMILY) || le32(b + 28) != lay->family) return UF2_BAD_FAMILY;
  uint32_t addr = le32(b + 12), size = le32(b + 16), no = le32(b + 20), num = le32(b + 24);
  if (size < 8 || size > UF2_MAX_PAYLOAD || (size & 7u) || (addr & 7u)) return UF2_BAD_SIZE;
  if (num == 0 || num > UF2_MAX_BLOCKS || no >= num) return UF2_BAD_BLOCKNO;
  if (out) {
    out->flags = flags; out->target_addr = addr; out->payload_size = size; out->block_no = no;
    out->num_blocks = num; out->family = le32(b + 28); out->data = b + 32;
  }
  return UF2_OK;
}

static int overlaps(uint32_t a0, uint32_t a1, uint32_t b0, uint32_t b1) { return a0 < b1 && b0 < a1; }

uf2_status_t uf2_addr_check(const uf2_layout_t *lay, uint32_t addr, uint32_t len) {
  if (len == 0) return UF2_OUT_OF_RANGE;
  uint32_t end = addr + len;
  if (end < addr) return UF2_OUT_OF_RANGE;                      /* wrapped */
  if (overlaps(addr, end, 0, lay->app_base)) return UF2_IN_BOOTLOADER;
  if (overlaps(addr, end, lay->nonmain_base, lay->nonmain_end)) return UF2_IN_NONMAIN;
  if (addr >= lay->app_base && end <= lay->app_end) return UF2_OK;
  return UF2_OUT_OF_RANGE;
}

/* ---- session ---- */
static int bit_get(const uint8_t *m, uint32_t i) { return (m[i >> 3] >> (i & 7u)) & 1; }
static void bit_set(uint8_t *m, uint32_t i) { m[i >> 3] |= (uint8_t) (1u << (i & 7u)); }

void uf2_session_init(uf2_session_t *s, const uf2_layout_t *lay, const uf2_flash_t *fl) {
  memset(s, 0, sizeof *s); s->lay = lay; s->fl = *fl;
}

static void abort_transfer(uf2_session_t *s) { s->aborted = 1; s->active = 0; }

static void restart(uf2_session_t *s) {
  const uf2_layout_t *l = s->lay; uf2_flash_t f = s->fl;
  memset(s, 0, sizeof *s); s->lay = l; s->fl = f;
}

uf2_result_t uf2_session_block(uf2_session_t *s, const uint8_t *blk, size_t len) {
  uf2_block_t b;
  uf2_status_t st = uf2_parse(blk, len, s->lay, &b);
  if (st == UF2_SHORT || st == UF2_BAD_MAGIC) return UF2_X_IGNORED;   /* not a UF2 block: the host wrote FAT or directory data */
  if (st == UF2_OK) st = uf2_addr_check(s->lay, b.target_addr, b.payload_size);
  if (st != UF2_OK) { s->last_status = st; abort_transfer(s); return UF2_X_REFUSED; }
  if (s->done) return UF2_X_DUPLICATE;               /* complete: a late re-write of a block changes nothing */
  if (s->aborted) {
    if (b.block_no != 0) return UF2_X_ABORTED;
    restart(s);                                    /* block 0 of a new file: begin again */
  }
  if (s->active && b.num_blocks != s->num_blocks) {  /* a different file started */
    if (b.block_no != 0) { s->last_status = UF2_BAD_BLOCKNO; abort_transfer(s); return UF2_X_REFUSED; }
    restart(s);
  }
  if (!s->active) {
    if (s->fl.begin && s->fl.begin(s->fl.ctx)) { abort_transfer(s); return UF2_X_FLASH_ERROR; }
    s->active = 1; s->num_blocks = b.num_blocks;
  }
  if (bit_get(s->blocks_seen, b.block_no)) {         /* seen before: same content is fine, different content is not */
    uint8_t cur[UF2_MAX_PAYLOAD];
    s->fl.read(s->fl.ctx, b.target_addr, cur, b.payload_size);
    if (memcmp(cur, b.data, b.payload_size) == 0) return UF2_X_DUPLICATE;
    s->last_status = UF2_BAD_BLOCKNO; abort_transfer(s); return UF2_X_REFUSED;
  }
  uint32_t a = b.target_addr, rel = a - s->lay->app_base;
  for (uint32_t w = 0; w < b.payload_size; w += 8)        /* a word programmed by another block cannot be programmed again */
    if (bit_get(s->word_written, (rel + w) >> 3)) { s->last_status = UF2_BAD_BLOCKNO; abort_transfer(s); return UF2_X_REFUSED; }
  for (uint32_t sec = a & ~(UF2_SECTOR - 1u); sec < a + b.payload_size; sec += UF2_SECTOR) {
    uint32_t si = (sec - s->lay->app_base) / UF2_SECTOR;     /* sec may start below app_base only if app_base is not sector aligned */
    if (!bit_get(s->sector_erased, si)) {
      if (s->fl.erase(s->fl.ctx, sec)) { abort_transfer(s); return UF2_X_FLASH_ERROR; }
      bit_set(s->sector_erased, si);
    }
  }
  uint8_t back[UF2_MAX_PAYLOAD];
  if (s->fl.program(s->fl.ctx, a, b.data, b.payload_size)) { abort_transfer(s); return UF2_X_FLASH_ERROR; }
  s->fl.read(s->fl.ctx, a, back, b.payload_size);
  if (memcmp(back, b.data, b.payload_size)) { abort_transfer(s); return UF2_X_FLASH_ERROR; }
  for (uint32_t w = 0; w < b.payload_size; w += 8) bit_set(s->word_written, (rel + w) >> 3);
  bit_set(s->blocks_seen, b.block_no);
  if (a + b.payload_size > s->hi_addr) s->hi_addr = a + b.payload_size;
  s->received++;
  if (s->received == s->num_blocks) { s->active = 0; s->done = 1; return UF2_X_DONE; }
  return UF2_X_ACCEPTED;
}
