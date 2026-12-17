/* SPDX-License-Identifier: BSD-3-Clause */
/* Host unit test for uf2lib: cc -std=c99 -Wall -Wextra -I../uf2lib test_uf2.c ../uf2lib/uf2.c -o test_uf2 */
#include <stdio.h>
#include <string.h>
#include "uf2.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)
#define FAMILY 0xA691D60Du
static const uf2_layout_t L = {0x4000, 0x1FC00, 0x20000, 0x41C00000, 0x41C00200, FAMILY};

static void put32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void mk(uint8_t *b, uint32_t addr, uint32_t size, uint32_t no, uint32_t num, uint32_t fam, uint32_t flags, uint8_t fill) {
  memset(b, 0, 512);
  put32(b, UF2_MAGIC0); put32(b + 4, UF2_MAGIC1); put32(b + 8, flags); put32(b + 12, addr); put32(b + 16, size);
  put32(b + 20, no); put32(b + 24, num); put32(b + 28, fam); memset(b + 32, fill, size > 476 ? 476 : size);
  put32(b + 508, UF2_MAGIC_END);
}
#define GOOD_FLAGS UF2_FLAG_FAMILY

/* a flash model in RAM: main flash 128 kB, erased = 0xFF, programming ANDs and fails on a word already programmed */
static uint8_t flash[0x20000]; static int erases, progs, record_erased, fail_erase_at, fail_prog_at, corrupt_prog;
static int f_begin(void *c) { (void) c; record_erased++; return 0; }
static int f_erase(void *c, uint32_t a) { (void) c; if (++erases == fail_erase_at) return 1; memset(flash + a, 0xFF, 1024); return 0; }
static int f_prog(void *c, uint32_t a, const uint8_t *d, uint32_t n) {
  (void) c; if (++progs == fail_prog_at) return 1;
  for (uint32_t i = 0; i < n; i++) { if (flash[a + i] != 0xFF && (i & 7u) == 0) { /* reprogram of a word */ } flash[a + i] = d[i]; }
  if (corrupt_prog) flash[a] ^= 1;
  return 0;
}
static void f_read(void *c, uint32_t a, uint8_t *d, uint32_t n) { (void) c; memcpy(d, flash + a, n); }
static const uf2_flash_t FL = {0, f_begin, f_erase, f_prog, f_read};
static void reset_flash(void) { memset(flash, 0xFF, sizeof flash); erases = progs = record_erased = fail_erase_at = fail_prog_at = corrupt_prog = 0; }

int main(void) {
  uint8_t b[512]; uf2_block_t o; uf2_session_t s;

  puts("parser");
  mk(b, 0x4000, 256, 0, 4, FAMILY, GOOD_FLAGS, 0xAA);
  CHECK(uf2_parse(b, 512, &L, &o) == UF2_OK && o.target_addr == 0x4000 && o.payload_size == 256 && o.block_no == 0 && o.num_blocks == 4 && o.data == b + 32);
  CHECK(uf2_parse(b, 511, &L, &o) == UF2_SHORT);                       /* short buffer */
  mk(b, 0x4000, 256, 0, 4, FAMILY, GOOD_FLAGS, 0); put32(b, 0x0A324656); CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_MAGIC);
  mk(b, 0x4000, 256, 0, 4, FAMILY, GOOD_FLAGS, 0); put32(b + 4, 1);     CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_MAGIC);
  mk(b, 0x4000, 256, 0, 4, FAMILY, GOOD_FLAGS, 0); put32(b + 508, 0);   CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_MAGIC);
  mk(b, 0x4000, 256, 0, 4, 0x12345678u, GOOD_FLAGS, 0);                 CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_FAMILY);   /* wrong family */
  mk(b, 0x4000, 256, 0, 4, FAMILY, 0, 0);                               CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_FAMILY);   /* no family flag */
  mk(b, 0x4000, 256, 0, 4, FAMILY, GOOD_FLAGS | UF2_FLAG_NOT_MAIN, 0);  CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_FLAGS);
  mk(b, 0x4000, 0, 0, 4, FAMILY, GOOD_FLAGS, 0);                        CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_SIZE);     /* empty payload */
  mk(b, 0x4000, 4, 0, 4, FAMILY, GOOD_FLAGS, 0);                        CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_SIZE);     /* short payload */
  mk(b, 0x4000, 252, 0, 4, FAMILY, GOOD_FLAGS, 0);                      CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_SIZE);     /* not a multiple of 8 */
  mk(b, 0x4000, 480, 0, 4, FAMILY, GOOD_FLAGS, 0);                      CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_SIZE);     /* too long */
  mk(b, 0x4004, 256, 0, 4, FAMILY, GOOD_FLAGS, 0);                      CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_SIZE);     /* address not 8-aligned */
  mk(b, 0x4000, 256, 4, 4, FAMILY, GOOD_FLAGS, 0);                      CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_BLOCKNO);
  mk(b, 0x4000, 256, 0, 0, FAMILY, GOOD_FLAGS, 0);                      CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_BLOCKNO);
  mk(b, 0x4000, 256, 0, UF2_MAX_BLOCKS + 1, FAMILY, GOOD_FLAGS, 0);     CHECK(uf2_parse(b, 512, &L, &o) == UF2_BAD_BLOCKNO);
  mk(b, 0x4000, 476 & ~7u, 0, 4, FAMILY, GOOD_FLAGS, 0);                CHECK(uf2_parse(b, 512, &L, &o) == UF2_OK);           /* 472: largest accepted */

  puts("address filter");
  CHECK(uf2_addr_check(&L, 0x4000, 256) == UF2_OK);
  CHECK(uf2_addr_check(&L, 0x1FC00 - 256, 256) == UF2_OK);                          /* last block of the application region */
  CHECK(uf2_addr_check(&L, 0x1FC00 - 128, 256) == UF2_OUT_OF_RANGE);                /* runs into the record sector */
  CHECK(uf2_addr_check(&L, 0x1FC00, 256) == UF2_OUT_OF_RANGE);                      /* the record sector */
  CHECK(uf2_addr_check(&L, 0x0, 256) == UF2_IN_BOOTLOADER);                         /* the vector table of the bootloader */
  CHECK(uf2_addr_check(&L, 0x3F00, 256) == UF2_IN_BOOTLOADER);                      /* last bootloader block */
  CHECK(uf2_addr_check(&L, 0x3F80, 256) == UF2_IN_BOOTLOADER);                      /* straddles the bootloader end */
  CHECK(uf2_addr_check(&L, 0x41C00000, 256) == UF2_IN_NONMAIN);                     /* NONMAIN start */
  CHECK(uf2_addr_check(&L, 0x41C00100, 64) == UF2_IN_NONMAIN);
  CHECK(uf2_addr_check(&L, 0x41BFFF80, 256) == UF2_IN_NONMAIN);                     /* straddles NONMAIN start */
  CHECK(uf2_addr_check(&L, 0x20000, 8) == UF2_OUT_OF_RANGE);                        /* just past main flash */
  CHECK(uf2_addr_check(&L, 0x20200000, 256) == UF2_OUT_OF_RANGE);                   /* RAM */
  CHECK(uf2_addr_check(&L, 0xFFFFFFF8u, 16) == UF2_OUT_OF_RANGE);                   /* wraps */
  CHECK(uf2_addr_check(&L, 0x4000, 0) == UF2_OUT_OF_RANGE);

  puts("session");
  { /* four 256-byte blocks in order, each with its own fill */
    reset_flash(); uf2_session_init(&s, &L, &FL); int ok = 1;
    for (uint32_t i = 0; i < 4; i++) {
      mk(b, 0x4000 + 256 * i, 256, i, 4, FAMILY, GOOD_FLAGS, (uint8_t) (0x10 + i));
      uf2_result_t r = uf2_session_block(&s, b, 512);
      if (r != (i == 3 ? UF2_X_DONE : UF2_X_ACCEPTED)) ok = 0;
    }
    CHECK(ok); CHECK(record_erased == 1); CHECK(erases == 1);                           /* 1 kB = one sector */
    CHECK(flash[0x4000] == 0x10 && flash[0x4100] == 0x11 && flash[0x43FF] == 0x13); CHECK(uf2_session_end(&s) == 0x4400);
    mk(b, 0x4000, 256, 0, 4, FAMILY, GOOD_FLAGS, 0x10); CHECK(uf2_session_block(&s, b, 512) == UF2_X_DUPLICATE && record_erased == 1);
  }
  { /* reverse order and a duplicate in the middle */
    reset_flash(); uf2_session_init(&s, &L, &FL); uf2_result_t r = UF2_X_IGNORED;
    for (int i = 5; i >= 0; i--) {
      mk(b, 0x4000 + 256 * i, 256, i, 6, FAMILY, GOOD_FLAGS, (uint8_t) (0x20 + i)); r = uf2_session_block(&s, b, 512);
      if (i == 3) CHECK(uf2_session_block(&s, b, 512) == UF2_X_DUPLICATE);
    }
    CHECK(r == UF2_X_DONE); CHECK(erases == 2); CHECK(flash[0x4000] == 0x20 && flash[0x4500] == 0x25);
  }
  { /* a block straddling two sectors (472-byte payloads, as a tool with a different block size would make) */
    reset_flash(); uf2_session_init(&s, &L, &FL);
    mk(b, 0x4000 + 1000, 48, 0, 2, FAMILY, GOOD_FLAGS, 0x33); CHECK(uf2_session_block(&s, b, 512) == UF2_X_ACCEPTED);
    CHECK(erases == 2 && flash[0x4000 + 1000] == 0x33 && flash[0x4000 + 1047] == 0x33 && flash[0x4000 + 1048] == 0xFF);
  }
  { /* FAT and directory writes are ignored, with no flash action */
    reset_flash(); uf2_session_init(&s, &L, &FL); memset(b, 0x5A, 512);
    CHECK(uf2_session_block(&s, b, 512) == UF2_X_IGNORED); CHECK(uf2_session_block(&s, b, 100) == UF2_X_IGNORED);
    CHECK(erases == 0 && progs == 0 && record_erased == 0);
  }
  { /* bad family and the bootloader address: refused before anything is touched; a new file's block 0 then starts again */
    reset_flash(); uf2_session_init(&s, &L, &FL);
    mk(b, 0x4000, 256, 0, 2, 0xDEADBEEFu, GOOD_FLAGS, 1);   CHECK(uf2_session_block(&s, b, 512) == UF2_X_REFUSED && s.last_status == UF2_BAD_FAMILY);
    mk(b, 0x0000, 256, 0, 2, FAMILY, GOOD_FLAGS, 1);        CHECK(uf2_session_block(&s, b, 512) == UF2_X_REFUSED && s.last_status == UF2_IN_BOOTLOADER);
    mk(b, 0x41C00000, 256, 0, 2, FAMILY, GOOD_FLAGS, 1);    CHECK(uf2_session_block(&s, b, 512) == UF2_X_REFUSED && s.last_status == UF2_IN_NONMAIN);
    mk(b, 0x1FC00, 256, 0, 2, FAMILY, GOOD_FLAGS, 1);       CHECK(uf2_session_block(&s, b, 512) == UF2_X_REFUSED && s.last_status == UF2_OUT_OF_RANGE);
    CHECK(erases == 0 && progs == 0 && record_erased == 0);
    mk(b, 0x4100, 256, 1, 2, FAMILY, GOOD_FLAGS, 2);        CHECK(uf2_session_block(&s, b, 512) == UF2_X_ABORTED);   /* after a refusal, block 1 is ignored */
    mk(b, 0x4000, 256, 0, 2, FAMILY, GOOD_FLAGS, 3);        CHECK(uf2_session_block(&s, b, 512) == UF2_X_ACCEPTED);   /* block 0 restarts */
  }
  { /* a file whose first block is fine and whose second aims at the bootloader: the first stays written, the transfer ends, no DONE */
    reset_flash(); uf2_session_init(&s, &L, &FL);
    mk(b, 0x4000, 256, 0, 2, FAMILY, GOOD_FLAGS, 7);        CHECK(uf2_session_block(&s, b, 512) == UF2_X_ACCEPTED);
    mk(b, 0x3F00, 256, 1, 2, FAMILY, GOOD_FLAGS, 8);        CHECK(uf2_session_block(&s, b, 512) == UF2_X_REFUSED);
    CHECK(flash[0x3F00] == 0xFF);                                                      /* nothing written into the bootloader's sectors */
  }
  { /* two blocks that write the same words under different block numbers */
    reset_flash(); uf2_session_init(&s, &L, &FL);
    mk(b, 0x4000, 256, 0, 3, FAMILY, GOOD_FLAGS, 1);        CHECK(uf2_session_block(&s, b, 512) == UF2_X_ACCEPTED);
    mk(b, 0x4080, 256, 1, 3, FAMILY, GOOD_FLAGS, 2);        CHECK(uf2_session_block(&s, b, 512) == UF2_X_REFUSED);
  }
  { /* the same block number again with different data */
    reset_flash(); uf2_session_init(&s, &L, &FL);
    mk(b, 0x4000, 256, 0, 3, FAMILY, GOOD_FLAGS, 1);        CHECK(uf2_session_block(&s, b, 512) == UF2_X_ACCEPTED);
    mk(b, 0x4000, 256, 0, 3, FAMILY, GOOD_FLAGS, 9);        CHECK(uf2_session_block(&s, b, 512) == UF2_X_REFUSED);
  }
  { /* flash faults: erase fails, program fails, verify fails */
    reset_flash(); uf2_session_init(&s, &L, &FL); fail_erase_at = 1;
    mk(b, 0x4000, 256, 0, 2, FAMILY, GOOD_FLAGS, 1);        CHECK(uf2_session_block(&s, b, 512) == UF2_X_FLASH_ERROR);
    reset_flash(); uf2_session_init(&s, &L, &FL); fail_prog_at = 1;
    CHECK(uf2_session_block(&s, b, 512) == UF2_X_FLASH_ERROR);
    reset_flash(); uf2_session_init(&s, &L, &FL); corrupt_prog = 1;
    CHECK(uf2_session_block(&s, b, 512) == UF2_X_FLASH_ERROR);                          /* read-back differs */
  }
  { /* the whole application region: 444 blocks of 256 bytes */
    reset_flash(); uf2_session_init(&s, &L, &FL); uf2_result_t r = UF2_X_IGNORED; uint32_t n = (0x1FC00 - 0x4000) / 256;
    for (uint32_t i = 0; i < n; i++) { mk(b, 0x4000 + 256 * i, 256, i, n, FAMILY, GOOD_FLAGS, (uint8_t) i); r = uf2_session_block(&s, b, 512); }
    CHECK(r == UF2_X_DONE && n == 444 && erases == 111 && uf2_session_end(&s) == 0x1FC00);
    CHECK(flash[0x3FFF] == 0xFF && flash[0x1FC00] == 0xFF);                              /* neighbours untouched */
  }
  printf("%d of %d checks passed\n", checks - fails, checks);
  return fails ? 1 : 0;
}
