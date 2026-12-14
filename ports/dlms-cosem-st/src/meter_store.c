#include "meter_port.h"
#include "meter_store.h"

#define SLOT 16u
static uint32_t g_base, g_slots, g_wp;     /* g_wp = slot index of the next write */
static uint32_t g_seq;

static uint16_t crc16(const uint8_t *p, unsigned n) {
  uint16_t c = 0xFFFFu;
  while (n--) { c ^= (uint16_t)(*p++) << 8; for (int i = 0; i < 8; i++) c = (c & 0x8000u) ? (uint16_t)((c << 1) ^ 0x1021u) : (uint16_t)(c << 1); }
  return c;
}
static uint32_t slot_addr(uint32_t s) { return g_base + s * SLOT; }
static int slot_empty(uint32_t s) { return METER_FLASH_RD64(slot_addr(s)) == ~0ull && METER_FLASH_RD64(slot_addr(s) + 8) == ~0ull; }
static int slot_read(uint32_t s, meter_rec_t *r) {
  uint64_t d0 = METER_FLASH_RD64(slot_addr(s)), d1 = METER_FLASH_RD64(slot_addr(s) + 8);
  if ((d1 >> 56) != 0xA5u) return -1;
  uint8_t b[9]; memcpy(b, &d0, 8); b[8] = (uint8_t)(d1 >> 32);
  uint8_t c[13]; memcpy(c, b, 9); uint32_t seq = (uint32_t)d1; memcpy(c + 9, &seq, 4);
  if (crc16(c, 13) != (uint16_t)(d1 >> 40)) return -1;
  r->a = (uint32_t)d0; r->b = (uint32_t)(d0 >> 32); r->seq = seq; r->type = (uint8_t)(d1 >> 32);
  return 0;
}
int store_init(uint32_t base) {
  g_base = base; g_slots = METER_STORE_PAGES * FLASH_PAGE_SIZE / SLOT; g_wp = 0; g_seq = 0;
  int found = 0;
  for (uint32_t s = 0; s < g_slots; s++) {
    uint32_t prev = (s + g_slots - 1) % g_slots;
    if (slot_empty(s) && !slot_empty(prev)) { g_wp = s; found = 1; }
    meter_rec_t r; if (slot_read(s, &r) == 0 && r.seq >= g_seq) g_seq = r.seq + 1;
  }
  if (!found) g_wp = 0;
  /* a write point on a page start means the page may hold old data if it was not erased: erase before first use */
  return 0;
}
static int erase_page_of(uint32_t slot) {
  FLASH_EraseInitTypeDef e = { FLASH_TYPEERASE_PAGES, 0, (slot_addr(slot) - FLASH_BASE) / FLASH_PAGE_SIZE, 1 };
  uint32_t pe;
  return HAL_FLASHEx_Erase(&e, &pe) == HAL_OK ? 0 : -1;
}
int store_append(uint8_t type, uint32_t a, uint32_t b) {
  int rc = 0;
  HAL_FLASH_Unlock();
  uint32_t per_page = FLASH_PAGE_SIZE / SLOT;
  if (g_wp % per_page == 0 && !slot_empty(g_wp)) { if (erase_page_of(g_wp)) { rc = -1; goto out; } }   /* oldest page goes */
  if (!slot_empty(g_wp)) { g_wp = (g_wp + 1) % g_slots; rc = -2; goto out; }                       /* never program over data */
  {
    uint64_t d0 = (uint64_t)a | ((uint64_t)b << 32);
    uint8_t c[13]; memcpy(c, &d0, 8); c[8] = type; memcpy(c + 9, &g_seq, 4);
    uint64_t d1 = (uint64_t)g_seq | ((uint64_t)type << 32) | ((uint64_t)crc16(c, 13) << 40) | (0xA5ull << 56);
    if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, slot_addr(g_wp), d0) != HAL_OK) { rc = -3; goto out; }
    if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, slot_addr(g_wp) + 8, d1) != HAL_OK) { rc = -4; goto out; }   /* commit marker last */
    g_seq++; g_wp = (g_wp + 1) % g_slots;
    if (g_wp % per_page == 0) { if (erase_page_of(g_wp)) rc = -1; }                                   /* prepare the next page now */
  }
out:
  HAL_FLASH_Lock();
  return rc;
}
/* Walk the ring oldest to newest: from the write point forward, wrapping. */
static int nth(uint8_t type, uint32_t index, meter_rec_t *out, uint32_t *count) {
  uint32_t n = 0;
  for (uint32_t k = 0; k < g_slots; k++) {
    uint32_t s = (g_wp + k) % g_slots; meter_rec_t r;
    if (slot_read(s, &r) == 0 && r.type == type) { if (out && n == index) { *out = r; return 0; } n++; }
  }
  if (count) *count = n;
  return out ? -1 : 0;
}
uint32_t store_count(uint8_t type) { uint32_t n = 0; nth(type, 0, 0, &n); return n; }
int store_get(uint8_t type, uint32_t index, meter_rec_t *out) { return nth(type, index, out, 0); }
int store_last(uint8_t type, meter_rec_t *out) { uint32_t n = store_count(type); return n ? store_get(type, n - 1, out) : -1; }
